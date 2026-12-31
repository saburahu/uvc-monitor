#pragma once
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
  DWORD disk = 0;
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
  DWORD serial = 0;
};
Space inspect(const Plan &p, bool writable = true) {
  Space s;
  ULARGE_INTEGER free{};
  wchar_t root[MAX_PATH]{};
  if (p.folder.empty() || !GetVolumePathNameW(p.folder.c_str(), root, MAX_PATH) ||
      !GetVolumeInformationW(root, nullptr, 0, &s.serial, nullptr, nullptr, nullptr, 0) ||
      !GetDiskFreeSpaceExW(p.folder.c_str(), &free, nullptr, nullptr)) {
    s.reason = L"録画先が見つかりません";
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
    auto name = fs::path(p.folder) / (S(L".uvc-") + text);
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
    for (int i = 0;; i++) {
      S candidate =
          (fs::path(p.folder) / (S(name) + (i ? L"-" + to_wstring(i) : L"") + L".mp4")).wstring();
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
  void write(const Packet &pkt) {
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
  DWORD volumeId = 0;
  // Tests substitute a missing folder without unplugging a user's drive.
  Space (*checkSpace)(const Plan &, bool) = inspect;
  void finish(S why = L"") {
    lock_guard lk(gate);
    if (!why.empty() && reason.empty())
      reason = why;
    stop = true;
    ready.notify_all();
  }
  void extend(int minutes) {
    double old = limit.load();
    limit = minutes ? (old ? old : elapsed()) + minutes * 60. : 0;
  }
  double elapsed() { return writing ? max(0., now() - epoch) : 0; }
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
      sourceBase = source;
    }
    LONGLONG pts = llround((at - epoch) * ticks);
    if (source >= 0 && sourceBase >= 0)
      pts = llround((firstVideo - epoch) * ticks) + source - sourceBase;
    // Ignore a broken camera clock rather than producing a multi-hour sample gap.
    if (abs(pts - llround((at - epoch) * ticks)) > 2 * ticks) {
      pts = llround((at - epoch) * ticks);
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
    if (!writing || stop || !plan.audio || at < epoch)
      return;
    if (queue.size() > 150) {
      reason = L"録音処理が追いつきません";
      stop = true;
      return;
    }
    Packet p;
    p.duration = frames * ticks / 48000;
    p.pts = llround((at - epoch) * ticks);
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
        failed = true;
        result =
            writing ? L"録画書き込み失敗・MP4が破損した可能性があります" + error(hr)
                    : (plan.hevc ? L"HEVC録画失敗・H.264を選択" : L"H.264録画失敗・形式と保存先を確認") +
                          error(hr);
      } catch (...) {
        failed = true;
        result = L"録画エラー・ファイルを確認してください";
      }
      writing = false;
      {
        lock_guard lk(gate);
        queue.clear();
      }
      CoUninitialize();
      done = true;
    });
  }
  void encode() {
    auto p = plan;
    auto space = inspect(p);
    if (p.disk && p.disk != space.serial)
      space.reason = L"録画先ディスクが異なります";
    if (!space.reason.empty()) {
      failed = true;
      result = space.reason;
      return;
    }
    if (!p.width || !p.height || !p.n || !p.d || ((p.width | p.height) & 1))
      throw MF_E_INVALIDMEDIATYPE;
    volumeId = space.serial;
    Encoder encoder;
    for (int attempt = 0; attempt < 2; attempt++) {
      try {
        encoder.open(p, attempt == 0);
        break;
      } catch (HRESULT) {
        encoder.writer.Reset();
        if (!encoder.path.empty())
          DeleteFileW(encoder.path.c_str());
        if (attempt)
          throw;
        encoder = Encoder{};
      }
    }
    path = encoder.path;
    hardware = encoder.hardware;
    epoch = now();
    writing = true;
    double lastCheck = epoch, lastVideo = epoch, lastAudio = epoch;
    int i = 0;
    try {
      while (true) {
        double t = now(), e = t - epoch;
        double duration = limit.load();
        if (!stop && duration > 0 && e >= duration)
          finish();
        if (p.synthetic && !stop && e - (double(i) * p.d / p.n) > .25) {
          int due = int(e * p.n / p.d);
          drops += due - i;
          i = due;
        }
        if (!stop && t - lastCheck > .5) {
          auto s = checkSpace(p, false);
          lastCheck = t;
          if (s.serial != volumeId || !s.reason.empty()) {
            failed = true;
            finish(L"録画先切断または容量不足・保存状態を確認");
          } else if (!p.synthetic && t - lastVideo > 4)
            finish(L"映像入力停止");
          else if (p.audio && t - lastAudio > 3)
            finish(L"録音入力停止");
        }
        if (p.synthetic && !stop && e >= double(i) * p.d / p.n) {
          LONGLONG pts = ticks * i * p.d / p.n;
          Packet frame{p.synthetic, {}, pts, ticks * p.d / p.n};
          encoder.write(frame);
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
            encoder.write(a);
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
        if (duration > 0 && packet.pts >= duration * ticks)
          continue;
        encoder.write(packet);
        if (packet.image) {
          written++;
          lastVideo = now();
        } else {
          sounds++;
          lastAudio = now();
        }
      }
    } catch (...) {
      stop = true;
      encoder.writer->Finalize();
      throw;
    }
    check(encoder.writer->Finalize());
    writing = false;
    encoder.writer.Reset();
    if (!written || (p.audio && !sounds)) {
      failed = true;
      result = L"映像または録音データがありません・ファイルを確認";
      return;
    }
    lock_guard lk(gate);
    result = (reason.empty() ? S() : reason + L"  ") + (failed ? L"" : L"保存完了  ") +
             fs::path(path).filename().wstring() + L"  落ち " + to_wstring(drops.load()) + L"枚";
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
