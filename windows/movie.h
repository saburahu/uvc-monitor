#pragma once
#include <future>
#include <deque>
#include <condition_variable>
#include <filesystem>
#include <cstdio>
namespace fs = std::filesystem;
namespace movie {
constexpr LONGLONG ticks = 10000000;
struct Plan {
  S folder;
  UINT width = 1920, height = 1080, n = 60, d = 1;
  bool hevc = false, audio = false;
  int quality = 1;
  double seconds = 0;
  S destination;
  Image synthetic;
  bool tone = false;
  DWORD rate() const {
    struct Point {
      double pixels;
      double mb[6];
    };
    static constexpr Point points[] = {
        {10368000, {6, 3, 1.5, 3, 1.6, .8}},   {27648000, {8, 4, 2, 5, 2.5, 1.2}},
        {55296000, {12, 6, 3, 8, 4, 2}},       {62208000, {16, 8, 4, 10, 5, 2.5}},
        {124416000, {24, 12, 6, 15, 8, 4}},    {221184000, {40, 20, 10, 25, 13, 6}},
        {248832000, {60, 30, 15, 40, 20, 10}}, {497664000, {96, 48, 24, 60, 32, 16}}};
    double fps = double(n) / d,
           x = width * double(height) * (abs(fps - round(fps)) < .1 ? round(fps) : fps), px = 0, py = 0;
    for (auto &p : points) {
      double y = p.mb[quality + (hevc ? 3 : 0)];
      if (x <= p.pixels)
        return DWORD(max(.5, py + (y - py) * (x - px) / (p.pixels - px)) * 1e6);
      px = p.pixels;
      py = y;
    }
    return DWORD(min(4000000000., py * x / px * 1e6));
  }
  double bits() const { return double(rate()) + (audio ? 192000 : 0); }
};
struct Space {
  S reason;
  double available = 0;
  S id, resolved;
};
// Use the target directory, not the spelling of its drive letter or junction.
struct Directory {
  HANDLE handle;
  explicit Directory(const S &name, bool pin = false)
      : handle(CreateFileW(name.c_str(), FILE_READ_ATTRIBUTES,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | (pin ? 0 : FILE_SHARE_DELETE), nullptr,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr)) {}
  Directory(const Directory &) = delete;
  ~Directory() {
    if (handle != INVALID_HANDLE_VALUE)
      CloseHandle(handle);
  }
  Space identify() const {
    Space s;
    if (handle == INVALID_HANDLE_VALUE) {
      s.reason = L"保存先切断またはアクセス不可";
      return s;
    }
    s.reason = L"ディスクまたはフォルダーを識別できません";
    BY_HANDLE_FILE_INFORMATION info{};
    wchar_t path[32768]{};
    DWORD len = GetFinalPathNameByHandleW(handle, path, 32768, VOLUME_NAME_GUID);
    if (!len || len >= 32768 || !GetFileInformationByHandle(handle, &info) ||
        !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !info.dwVolumeSerialNumber)
      return s;
    S resolved(path);
    auto end = resolved.find(L'}');
    if (end == S::npos)
      return s;
    wchar_t format[32]{};
    if (!GetVolumeInformationByHandleW(handle, nullptr, 0, nullptr, nullptr, nullptr, format, 32))
      return s;
    bool persistent = !_wcsicmp(format, L"NTFS") || !_wcsicmp(format, L"ReFS");
    S key = resolved.substr(0, end + 1) + L"/" + to_wstring(info.dwVolumeSerialNumber) + L"/";
    FILE_ID_INFO id{};
    if (GetFileInformationByHandleEx(handle, FileIdInfo, &id, sizeof(id))) {
      bool any = false;
      for (auto b : id.FileId.Identifier) {
        any |= b != 0;
        key += to_wstring(b) + L".";
      }
      if (!any)
        return s;
    } else {
      if (!info.nFileIndexHigh && !info.nFileIndexLow)
        return s;
      key += L"index-" + to_wstring(info.nFileIndexHigh) + L"." + to_wstring(info.nFileIndexLow);
    }
    if (!info.ftCreationTime.dwHighDateTime && !info.ftCreationTime.dwLowDateTime)
      return s;
    s.id = key + L"/" + to_wstring(info.ftCreationTime.dwHighDateTime) + L"." +
           to_wstring(info.ftCreationTime.dwLowDateTime);
    // FAT-family file indexes may change across mounts. Never persist them across launches.
    if (!persistent)
      s.id = L"session:" + s.id;
    s.resolved = resolved;
    s.reason.clear();
    return s;
  }
};
Space inspect(const Plan &p, bool writable = true) {
  Directory directory(p.folder);
  auto s = directory.identify();
  if (!s.reason.empty())
    return s;
  if (p.destination.empty() || s.id != p.destination) {
    s.reason = L"保存先ディスクまたはフォルダーが異なります・再選択してください";
    return s;
  }
  ULARGE_INTEGER free{};
  if (!GetDiskFreeSpaceExW(s.resolved.c_str(), &free, nullptr, nullptr)) {
    s.reason = L"保存先切断または空き容量取得失敗";
    return s;
  }
  s.available = double(free.QuadPart) - max(128000000., p.bits() * 3);
  if (s.available <= 0) {
    s.reason = L"空き容量不足";
    return s;
  }
  if (writable) {
    GUID g{};
    CoCreateGuid(&g);
    wchar_t text[48];
    StringFromGUID2(g, text, 48);
    auto name = fs::path(s.resolved) / (S(L".uvc-") + text);
    HANDLE h = CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE)
      s.reason = L"録画先に書き込めません";
    else
      CloseHandle(h);
  }
  return s;
}
struct Packet {
  Image image;
  vector<BYTE> pcm;
  LONGLONG pts = 0, duration = 0;
};
struct Encoder {
  P<IMFSinkWriter> writer;
  DWORD video = 0, audio = 0;
  S path;
  bool hardware = false;
  void open(const Plan &p, bool hw) {
    P<IMFByteStream> file;
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[90];
    swprintf(name, 90, L"UVC-%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
             t.wSecond);
    {
      Directory pin(p.folder, true);
      auto target = pin.identify();
      if (p.destination.empty() || target.id != p.destination)
        throw HRESULT_FROM_WIN32(ERROR_NOT_SAME_DEVICE);
      for (int i = 0;; i++) {
        S candidate =
            (fs::path(target.resolved) / (S(name) + (i ? L"-" + to_wstring(i) : L"") + L".mp4"))
                .wstring();
        HRESULT hr = MFCreateFile(MF_ACCESSMODE_WRITE, MF_OPENMODE_FAIL_IF_EXIST, MF_FILEFLAGS_NONE,
                                  candidate.c_str(), &file);
        if ((hr == HRESULT_FROM_WIN32(ERROR_FILE_EXISTS) ||
             hr == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)) &&
            i < 9999)
          continue;
        check(hr);
        path = candidate;
        break;
      }
    }
    P<IMFAttributes> opts;
    check(MFCreateAttributes(&opts, 3));
    check(opts->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hw));
    check(opts->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4));
    check(MFCreateSinkWriterFromURL(nullptr, file.Get(), opts.Get(), &writer));
    auto vt = [&](GUID sub) {
      P<IMFMediaType> m;
      check(MFCreateMediaType(&m));
      check(m->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
      check(m->SetGUID(MF_MT_SUBTYPE, sub));
      check(MFSetAttributeSize(m.Get(), MF_MT_FRAME_SIZE, p.width, p.height));
      check(MFSetAttributeRatio(m.Get(), MF_MT_FRAME_RATE, p.n, p.d));
      check(MFSetAttributeRatio(m.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
      check(m->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive));
      m->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
      m->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
      m->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
      m->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
      return m;
    };
    auto output = vt(p.hevc ? MFVideoFormat_HEVC : MFVideoFormat_H264);
    check(output->SetUINT32(MF_MT_AVG_BITRATE, p.rate()));
    check(writer->AddStream(output.Get(), &video));
    auto input = vt(MFVideoFormat_NV12);
    check(input->SetUINT32(MF_MT_DEFAULT_STRIDE, p.width));
    check(writer->SetInputMediaType(video, input.Get(), nullptr));
    if (p.audio) {
      auto at = [](bool aac) {
        P<IMFMediaType> m;
        check(MFCreateMediaType(&m));
        check(m->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio));
        check(m->SetGUID(MF_MT_SUBTYPE, aac ? MFAudioFormat_AAC : MFAudioFormat_PCM));
        check(m->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2));
        check(m->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000));
        check(m->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16));
        check(m->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, aac ? 24000 : 192000));
        if (!aac)
          check(m->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4));
        return m;
      };
      check(writer->AddStream(at(true).Get(), &audio));
      check(writer->SetInputMediaType(audio, at(false).Get(), nullptr));
    }
    check(writer->BeginWriting());
    P<IMFSinkWriterEx> ex;
    if (SUCCEEDED(writer.As(&ex)))
      for (DWORD i = 0; i < 12; i++) {
        P<IMFTransform> tr;
        GUID category{};
        if (FAILED(ex->GetTransformForStream(video, i, &category, &tr)) || !tr)
          break;
        P<IMFAttributes> attrs;
        UINT len = 0;
        if (SUCCEEDED(tr->GetAttributes(&attrs)) &&
            SUCCEEDED(attrs->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &len)) && len)
          hardware = true;
      }
  }
  // Convert the range-corrected, unscaled snapshot to limited-range BT.709 NV12.
  static void convert(const Frame &f, BYTE *dest) {
    auto uv = dest + f.w * f.h;
    for (UINT y = 0; y < f.h; y += 2) {
      auto a = (const BYTE *)(&f.pixels[y * f.w]);
      auto b = a + 4 * f.w;
      auto l = dest + y * f.w;
      for (UINT x = 0; x < f.w; x += 2, a += 8, b += 8) {
        auto lum = [](const BYTE *v) {
          return BYTE(16 + ((16 * v[0] + 157 * v[1] + 47 * v[2] + 128) >> 8));
        };
        l[x] = lum(a);
        l[x + 1] = lum(a + 4);
        l[f.w + x] = lum(b);
        l[f.w + x + 1] = lum(b + 4);
        int B = a[0] + a[4] + b[0] + b[4], G = a[1] + a[5] + b[1] + b[5], R = a[2] + a[6] + b[2] + b[6];
        *uv++ = BYTE(128 + ((112 * B - 86 * G - 26 * R + 512) >> 10));
        *uv++ = BYTE(128 + ((112 * R - 102 * G - 10 * B + 512) >> 10));
      }
    }
  }
  void write(const Packet &pkt, bool discontinuity) {
    DWORD size = pkt.image ? pkt.image->w * pkt.image->h * 3 / 2 : DWORD(pkt.pcm.size());
    P<IMFMediaBuffer> buf;
    check(MFCreateMemoryBuffer(size, &buf));
    BYTE *data;
    check(buf->Lock(&data, nullptr, nullptr));
    if (pkt.image)
      convert(*pkt.image, data);
    else
      memcpy(data, pkt.pcm.data(), size);
    check(buf->Unlock());
    check(buf->SetCurrentLength(size));
    P<IMFSample> sample;
    check(MFCreateSample(&sample));
    check(sample->AddBuffer(buf.Get()));
    check(sample->SetSampleTime(pkt.pts));
    check(sample->SetSampleDuration(pkt.duration));
    if (discontinuity)
      check(sample->SetUINT32(MFSampleExtension_Discontinuity, TRUE));
    check(writer->WriteSample(pkt.image ? video : audio, sample.Get()));
  }
};

struct Recorder {
  Plan plan;
  mutex gate;
  condition_variable ready;
  deque<Packet> queue;
  thread task;
  atomic<bool> active = false, stop = false, done = true, writing = false, failed = false,
               hardware = false;
  atomic<int> drops = 0, written = 0, sounds = 0;
  atomic<double> limit = 0, epoch = 0;
  S result, path, reason;
  int images = 0;
  double firstVideo = -1;
  LONGLONG sourceBase = -1, lastPts = -1, lastSound = -1;
  enum class Outcome { Normal, Partial, Failed, Uncertain };
  Outcome outcome = Outcome::Failed;
  enum class Fault { None, Write, Finalize, Encoder };
  Fault fault = Fault::None;
  bool timed = false;
  LONGLONG videoEnd = -1, audioEnd = -1;
  atomic<double> origin = 0;
  atomic<int> clipped = 0, rejected = 0;
  S problem;
  void finishLocked(S why) {
    if (!stop && !why.empty())
      reason = why;
    stop = true;
    ready.notify_all();
  }
  void deadlineStop(double t) {
    lock_guard lk(gate);
    double cut = limit.load();
    bool crossed = videoEnd >= llround(cut * ticks) && (!plan.audio || audioEnd >= llround(cut * ticks));
    if (!stop && origin > 0 && cut > 0 && (crossed || t - origin >= cut + (plan.synthetic ? 0 : .12))) {
      timed = true;
      finishLocked(L"");
    }
  }
  bool trim(Packet &pkt) {
    (pkt.image ? videoEnd : audioEnd) = pkt.pts;
    double seconds = limit.load();
    if (seconds <= 0)
      return true;
    LONGLONG remain = llround(seconds * ticks) - pkt.pts;
    if (remain <= 0) {
      rejected++;
      return false;
    }
    if (pkt.duration > remain) {
      clipped++;
      if (pkt.image)
        pkt.duration = remain;
      else {
        auto frames = remain * 48000 / ticks;
        if (!frames)
          return false;
        pkt.pcm.resize(size_t(frames) * 4);
        pkt.duration = frames * ticks / 48000;
      }
    }
    return true;
  }
  // Tests substitute a missing folder without unplugging a user's drive.
  Space (*checkSpace)(const Plan &, bool) = inspect;
  void finish(S why = L"") {
    lock_guard lk(gate);
    finishLocked(why);
  }
  void extend(int minutes) {
    lock_guard lk(gate);
    if (stop)
      return;
    double old = limit.load();
    limit = minutes ? (old ? old : elapsed()) + minutes * 60. : 0;
  }
  double elapsed() { return writing && origin > 0 ? max(0., now() - origin) : 0; }
  void video(Image f, double at, LONGLONG source) {
    if (!writing || stop)
      return;
    lock_guard lk(gate);
    if (!writing || stop || at < epoch)
      return;
    if (f->w != plan.width || f->h != plan.height) {
      stop = true;
      reason = L"入力解像度変更";
      return;
    }
    if (images >= 4) {
      drops++;
      return;
    }
    if (firstVideo < 0) {
      firstVideo = at;
      origin = at;
      sourceBase = source;
    }
    LONGLONG pts = llround((at - firstVideo) * ticks);
    if (source >= 0 && sourceBase >= 0)
      pts = source - sourceBase;
    // Ignore a broken camera clock rather than producing a multi-hour sample gap.
    if (abs(pts - llround((at - firstVideo) * ticks)) > 2 * ticks || pts < lastPts) {
      pts = llround((at - firstVideo) * ticks);
      sourceBase = -1;
    }
    if (pts <= lastPts) {
      drops++;
      return;
    }
    lastPts = pts;
    queue.push_back({f, {}, pts, ticks * plan.d / plan.n});
    images++;
    ready.notify_one();
  }
  void sound(const BYTE *src, UINT frames, double at) {
    if (!writing || stop)
      return;
    lock_guard lk(gate);
    if (!writing || stop || !plan.audio || firstVideo < 0 || at < firstVideo)
      return;
    if (queue.size() > 150) {
      reason = L"録音処理が追いつきません";
      stop = true;
      return;
    }
    Packet p;
    p.duration = frames * ticks / 48000;
    p.pts = llround((at - firstVideo) * ticks);
    if (lastSound >= 0 && abs(p.pts - lastSound) < 20000)
      p.pts = lastSound;
    if (p.pts < lastSound)
      p.pts = lastSound;
    lastSound = p.pts + p.duration;
    p.pcm.resize(frames * 4);
    if (src)
      memcpy(p.pcm.data(), src, p.pcm.size());
    queue.push_back(std::move(p));
    ready.notify_one();
  }
  void launch(Plan p) {
    if (task.joinable())
      task.join();
    plan = p;
    limit = p.seconds;
    drops = written = sounds = 0;
    stop = failed = hardware = false;
    problem.clear();
    videoEnd = audioEnd = -1;
    timed = false;
    origin = 0;
    clipped = rejected = 0;
    outcome = Outcome::Failed;
    result.clear();
    path.clear();
    reason.clear();
    queue.clear();
    images = 0;
    lastPts = lastSound = sourceBase = -1;
    firstVideo = -1;
    active = true;
    done = false;
    task = thread([this] {
      CoInitializeEx(nullptr, COINIT_MULTITHREADED);
      try {
        encode();
      } catch (HRESULT hr) {
        problem =
            (!writing ? (plan.hevc ? S(L"HEVC初期化失敗・H.264を選択") : S(L"エンコーダー初期化失敗"))
                      : S(L"録画エラー")) +
            error(hr);
      } catch (...) {
        problem = L"録画エラー";
      }
      writing = false;
      {
        lock_guard lk(gate);
        queue.clear();
        if (outcome == Outcome::Normal && (!reason.empty() || (plan.audio && !sounds)))
          outcome = Outcome::Partial;
        failed = outcome == Outcome::Uncertain || outcome == Outcome::Failed;
        result = outcome == Outcome::Normal    ? L"保存完了"
                 : outcome == Outcome::Partial ? L"部分保存"
                 : outcome == Outcome::Failed  ? L"録画失敗"
                                               : L"録画停止";
        if (!reason.empty())
          result += L"・" + reason;
        else if (timed)
          result += L"・指定時間に到達";
        else if (outcome == Outcome::Normal)
          result += L"・通常停止";
        if (plan.audio && !sounds)
          result += L"・音声なし（録音入力未受信）";
        if (!problem.empty())
          result += L"・" + problem;
        if (outcome == Outcome::Uncertain)
          result += L"・破損の可能性あり。ファイルを確認してください";
        if (!path.empty())
          result += L"  " + fs::path(path).filename().wstring();
        if (drops)
          result += L"  落ち " + to_wstring(drops.load()) + L"枚";
      }
      CoUninitialize();
      done = true;
    });
  }
  void encode() {
    auto p = plan;
    auto space = inspect(p);
    if (!space.reason.empty()) {
      problem = space.reason;
      return;
    }
    if (!p.width || !p.height || !p.n || !p.d || ((p.width | p.height) & 1))
      throw MF_E_INVALIDMEDIATYPE;
    if (fault == Fault::Encoder)
      throw E_FAIL;
    Encoder encoder;
    for (int attempt = 0; attempt < 2; attempt++) {
      try {
        encoder.open(p, attempt == 0);
        break;
      } catch (HRESULT) {
        encoder.writer.Reset();
        auto current = inspect(p, false);
        if (!current.reason.empty()) {
          problem = current.reason;
          return;
        }
        if (!encoder.path.empty()) {
          Directory pin(p.folder, true);
          if (pin.identify().id == p.destination)
            DeleteFileW(encoder.path.c_str());
        }
        if (attempt)
          throw;
        encoder = Encoder{};
      }
    }
    path = encoder.path;
    hardware = encoder.hardware;
    epoch = now();
    if (p.synthetic)
      origin = epoch.load();
    writing = true;
    double lastCheck = epoch, lastVideo = epoch, lastAudio = epoch;
    int i = 0;
    bool unsafe = false;
    LONGLONG audioThrough = 0;
    bool gap = false;
    auto output = [&](Packet &pkt) {
      if (!trim(pkt))
        return false;
      if (fault == Fault::Write && written >= 12)
        throw HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
      // Advance the missing stream without counting ticks as received audio.
      if (p.audio && pkt.image && pkt.pts - audioThrough >= ticks * 12 / 100) {
        audioThrough = pkt.pts - ticks / 10;
        check(encoder.writer->SendStreamTick(encoder.audio, audioThrough));
        gap = true;
      }
      encoder.write(pkt, !pkt.image && gap);
      if (!pkt.image) {
        audioThrough = pkt.pts + pkt.duration;
        gap = false;
      }
      return true;
    };
    try {
      while (true) {
        double t = now(), e = t - epoch;
        if (!stop && limit > 0)
          deadlineStop(t);
        if (p.synthetic && !stop && e - (double(i) * p.d / p.n) > .25) {
          int due = int(e * p.n / p.d);
          drops += due - i;
          i = due;
        }
        if (!stop && t - lastCheck > .5) {
          auto s = checkSpace(p, false);
          lastCheck = t;
          if (!s.reason.empty() || s.id != p.destination) {
            unsafe = true;
            finish(s.reason.empty() ? L"保存先変更" : s.reason);
          } else if (!p.synthetic && t - lastVideo > 4)
            finish(L"映像入力停止");
          else if (p.audio && t - lastAudio > 3)
            finish(L"音声入力停止");
        }
        if (p.synthetic && !stop && e >= double(i) * p.d / p.n) {
          LONGLONG pts = ticks * i * p.d / p.n;
          Packet frame{p.synthetic, {}, pts, ticks * p.d / p.n};
          if (!output(frame)) {
            Sleep(1);
            continue;
          }
          written++;
          if (p.audio) {
            Packet a;
            a.pts = pts;
            a.duration = frame.duration;
            UINT count = 48000 * p.d / p.n;
            a.pcm.resize(count * 4);
            if (p.tone)
              for (UINT k = 0; k < count; k++) {
                short v = short(8000 * sin(6.283185307 * 440 * (i * count + k) / 48000));
                memcpy(a.pcm.data() + k * 4, &v, 2);
                memcpy(a.pcm.data() + k * 4 + 2, &v, 2);
              }
            output(a);
            lastAudio = now();
            sounds++;
          }
          i++;
          continue;
        }
        Packet packet;
        {
          unique_lock lk(gate);
          if (queue.empty() && !stop)
            ready.wait_for(lk, chrono::milliseconds(p.synthetic ? 1 : 15));
          if (queue.empty()) {
            if (stop)
              break;
            continue;
          }
          packet = std::move(queue.front());
          queue.pop_front();
          if (packet.image)
            images--;
        }
        if (!output(packet))
          continue;
        if (packet.image) {
          written++;
          lastVideo = now();
        } else {
          sounds++;
          lastAudio = now();
        }
      }
    } catch (HRESULT hr) {
      finish();
      problem = L"書き込み失敗" + error(hr);
      if (hr == HRESULT_FROM_WIN32(ERROR_DISK_FULL))
        problem = L"空き容量不足・" + problem;
    }
    writing = false;
    HRESULT final = encoder.writer->Finalize();
    encoder.writer.Reset();
    if (fault == Fault::Finalize)
      final = E_FAIL;
    auto after = inspect(p, false);
    if (!after.reason.empty()) {
      unsafe = true;
      if (after.reason != reason)
        problem += (problem.empty() ? L"" : S(L"・")) + after.reason;
    }
    if (FAILED(final))
      problem += (problem.empty() ? L"" : S(L"・")) + L"MP4確定失敗" + error(final);
    if (!written)
      problem += (problem.empty() ? S() : S(L"・")) + L"映像なし";
    outcome = !written                    ? Outcome::Failed
              : (unsafe || FAILED(final)) ? Outcome::Uncertain
              : !problem.empty()          ? Outcome::Partial
                                          : Outcome::Normal;
  }
  void join() {
    if (task.joinable())
      task.join();
    active = false;
  }
  ~Recorder() {
    finish();
    join();
  }
};
inline Recorder rec;
inline atomic<bool> audioReady = false;
inline atomic<UINT> rateN = 0, rateD = 1;
} // namespace movie
