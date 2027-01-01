#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>
#include <d2d1.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <memory>
#include <algorithm>
#include <string>
#include <cmath>
using namespace std;
using Microsoft::WRL::ComPtr;
template <class T> using P = ComPtr<T>;
using S = wstring;
void check(HRESULT h) {
  if (FAILED(h))
    throw h;
}
S error(HRESULT hr) {
  wchar_t s[64];
  swprintf(s, 64, L" (0x%08X)", unsigned(hr));
  return s;
}
S rate(double v) {
  wchar_t b[48];
  swprintf(b, 48, L"%.3f fps", v);
  return b;
}
double now() {
  LARGE_INTEGER n, f;
  QueryPerformanceCounter(&n);
  QueryPerformanceFrequency(&f);
  return double(n.QuadPart) / f.QuadPart;
}
struct Mode {
  UINT w = 0, h = 0, n = 0, d = 0;
  GUID sub{};
  double fps() const { return d ? double(n) / d : 0; }
  S label(bool speed = true) const {
    wchar_t name[48];
    StringFromGUID2(sub, name, 48);
    S code = name;
    if (sub == MFVideoFormat_RGB32)
      code = L"RGB32";
    else if (sub == MFVideoFormat_ARGB32)
      code = L"ARGB32";
    else {
      S t;
      for (int i = 0; i < 4; i++)
        t += wchar_t((sub.Data1 >> (8 * i)) & 255);
      if (all_of(t.begin(), t.end(), [](auto c) { return c >= 32 && c < 127; }))
        code = t;
    }
    return to_wstring(w) + L"×" + to_wstring(h) + L"  " + code +
           (speed ? L"  " + (fps() ? rate(fps()) : L"fps 不明") : L"");
  }
  bool same(const Mode &b) const { return w == b.w && h == b.h && sub == b.sub; }
  bool direct() const {
    return sub == MFVideoFormat_NV12 || sub == MFVideoFormat_UYVY || sub == MFVideoFormat_YUY2 ||
           sub == MFVideoFormat_RGB32 || sub == MFVideoFormat_ARGB32;
  }
};
Mode mode(IMFMediaType *t) {
  Mode m;
  check(MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &m.w, &m.h));
  check(t->GetGUID(MF_MT_SUBTYPE, &m.sub));
  MFGetAttributeRatio(t, MF_MT_FRAME_RATE, &m.n, &m.d);
  return m;
}
enum RangeMode { Automatic, FullRange, LimitedRange };
atomic<int> rangeMode{Automatic};
struct Levels {
  bool full;
  const wchar_t *source;
  S label() const { return S(full ? L"フル" : L"リミテッド") + L"（" + source + L"）"; }
};
Levels resolveLevels(UINT tag, bool rgb, int choice) {
  if (choice != Automatic)
    return {choice == FullRange, L"手動"};
  if (tag == MFNominalRange_0_255 || tag == MFNominalRange_16_235)
    return {tag == MFNominalRange_0_255, L"形式情報"};
  return {rgb, L"推定"};
}
BYTE expandLevel(int v) { return BYTE(clamp(((v - 16) * 255 + 109) / 219, 0, 255)); }
struct Frame {
  Levels levels{true, L"合成"};
  UINT w, h;
  vector<DWORD> pixels;
  Frame(UINT x, UINT y) : w(x), h(y), pixels(size_t(x) * y) {}
};
using Image = shared_ptr<Frame>;
Image bars(bool ramp = false) {
  auto f = make_shared<Frame>(1920, 1080);
  f->levels = resolveLevels(MFNominalRange_0_255, true, rangeMode.load());
  if (ramp) {
    constexpr int patches[] = {0, 8, 15, 16, 17, 24, 32, 64, 128, 192, 224, 234, 235, 236, 247, 255};
    for (UINT y = 0; y < 1080; y++)
      for (UINT x = 0; x < 1920; x++) {
        int code = y < 720 ? patches[x / 120] : int(x * 256 / 1920);
        f->pixels[y * 1920 + x] = (f->levels.full ? code : expandLevel(code)) * 0x010101;
      }
    return f;
  }
  DWORD c[] = {0xffffff, 0xffff00, 0xffff, 0xff00, 0xff00ff, 0xff0000, 0xff, 0};
  for (UINT i = 0; i < f->pixels.size(); ++i)
    f->pixels[i] = c[i % 1920 / 240];
  return f;
}
void png(const Image &f, const wchar_t *path) {
  P<IWICImagingFactory> factory;
  check(
      CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)));
  P<IWICStream> stream;
  check(factory->CreateStream(&stream));
  check(stream->InitializeFromFilename(path, GENERIC_WRITE));
  P<IWICBitmapEncoder> enc;
  check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc));
  check(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache));
  P<IWICBitmapFrameEncode> frame;
  check(enc->CreateNewFrame(&frame, nullptr));
  check(frame->Initialize(nullptr));
  check(frame->SetSize(f->w, f->h));
  GUID fmt = GUID_WICPixelFormat24bppBGR;
  check(frame->SetPixelFormat(&fmt));
  if (fmt != GUID_WICPixelFormat24bppBGR)
    throw E_FAIL;
  P<IWICMetadataQueryWriter> meta;
  check(frame->GetMetadataQueryWriter(&meta));
  PROPVARIANT v{};
  v.vt = VT_UI1;
  v.bVal = 0;
  check(meta->SetMetadataByName(L"/sRGB/RenderingIntent", &v));
  vector<BYTE> row(f->w * 3);
  for (UINT y = 0; y < f->h; y++) {
    for (UINT x = 0; x < f->w; x++)
      memcpy(&row[x * 3], &f->pixels[y * f->w + x], 3);
    check(frame->WritePixels(1, UINT(row.size()), UINT(row.size()), row.data()));
  }
  check(frame->Commit());
  check(enc->Commit());
}
struct Signal {
  Mode m;
  int stride;
  UINT nominal;
  bool hd;
  Signal(IMFMediaType *t) : m(mode(t)) {
    if (!m.direct() || !m.w || !m.h || m.w > 16384 || m.h > 16384)
      throw MF_E_INVALIDMEDIATYPE;
    LONG pitch = 0;
    if (FAILED(MFGetStrideForBitmapInfoHeader(m.sub.Data1, m.w, &pitch)))
      pitch = 0;
    stride = int(MFGetAttributeUINT32(t, MF_MT_DEFAULT_STRIDE, pitch));
    nominal = MFGetAttributeUINT32(t, MF_MT_VIDEO_NOMINAL_RANGE, 0);
    hd = MFGetAttributeUINT32(t, MF_MT_YUV_MATRIX,
                              m.h >= 720 ? MFVideoTransferMatrix_BT709 : MFVideoTransferMatrix_BT601) ==
         MFVideoTransferMatrix_BT709;
  }
  Image unpack(IMFSample *s) {
    P<IMFMediaBuffer> b;
    check(s->ConvertToContiguousBuffer(&b));
    P<IMF2DBuffer> two;
    b.As(&two);
    BYTE *data = nullptr;
    LONG pitch = stride;
    DWORD len = 0;
    bool nv = m.sub == MFVideoFormat_NV12, uy = m.sub == MFVideoFormat_UYVY,
         rgb = m.sub == MFVideoFormat_RGB32 || m.sub == MFVideoFormat_ARGB32;
    if (!rgb && ((m.w & 1) || (nv && (m.h & 1))))
      throw E_INVALIDARG;
    auto out = make_shared<Frame>(m.w, m.h);
    out->levels = resolveLevels(nominal, rgb, rangeMode.load());
    const bool full = out->levels.full;
    static const auto lut = [] {
      array<BYTE, 256> values{};
      for (int i = 0; i < 256; i++)
        values[i] = expandLevel(i);
      return values;
    }();
    if (two)
      check(two->Lock2D(&data, &pitch));
    else {
      check(b->Lock(&data, nullptr, &len));
      if (abs(int64_t(pitch)) * (m.h + (nv ? m.h / 2 : 0)) > len) {
        b->Unlock();
        throw E_INVALIDARG;
      }
      if (pitch < 0)
        data -= int64_t(pitch) * (m.h - 1);
    }
    bool good = abs(int64_t(pitch)) >= m.w * (rgb ? 4 : nv ? 1 : 2) && (!nv || pitch > 0);
    if (good)
      for (UINT y = 0; y < m.h; y++) {
        auto src = data + int64_t(y) * pitch;
        auto dst = &out->pixels[y * m.w];
        if (rgb) {
          if (full)
            memcpy(dst, src, m.w * 4);
          else
            for (UINT x = 0; x < m.w; x++, src += 4)
              dst[x] = lut[src[0]] | (lut[src[1]] << 8) | (lut[src[2]] << 16);
          continue;
        }
        auto uv = nv ? data + (m.h + y / 2) * pitch : src;
        for (UINT x = 0; x < m.w; x += 2) {
          int u = uv[uy || nv ? 0 : 1] - 128, v = uv[nv ? 1 : uy ? 2 : 3] - 128;
          uv += nv ? 2 : 4;
          int r = (hd ? (full ? 403 : 459) : (full ? 359 : 409)) * v;
          int g = -(hd ? (full ? 48 : 55) : (full ? 88 : 100)) * u -
                  (hd ? (full ? 120 : 136) : (full ? 183 : 208)) * v;
          int b = (hd ? (full ? 475 : 541) : (full ? 454 : 516)) * u;
          for (int k = 0; k < 2; k++) {
            int l = (int(src[uy ? 1 : 0]) - (full ? 0 : 16)) * (full ? 256 : 298) + 128;
            src += nv ? 1 : 2;
            auto ch = [&](int c) { return clamp((l + c) >> 8, 0, 255); };
            *dst++ = (ch(r) << 16) | (ch(g) << 8) | ch(b);
          }
        }
      }
    if (two)
      two->Unlock2D();
    else
      b->Unlock();
    if (!good)
      throw E_INVALIDARG;
    return out;
  }
};
#include "movie.h"
struct Device {
  S name, id;
  GUID box{};
};
vector<Device> videos, audios;
vector<Mode> modes;
GUID usbBox(S path) {
  GUID box{};
  if (path.find(L"usb#") == S::npos && path.find(L"USB#") == S::npos)
    return box;
  wchar_t inst[512]{};
  ULONG size = sizeof inst;
  DEVPROPTYPE type;
  if (CM_Get_Device_Interface_PropertyW(path.c_str(), &DEVPKEY_Device_InstanceId, &type, (BYTE *)inst,
                                        &size, 0))
    return {};
  DEVINST node;
  if (CM_Locate_DevNodeW(&node, inst, 0))
    return {};
  size = sizeof box;
  CM_Get_DevNode_PropertyW(node, &DEVPKEY_Device_ContainerId, &type, (BYTE *)&box, &size, 0);
  return box;
}
void devices() {
  videos = {{L"合成テスト", L"bars"}};
  audios = {{L"なし", L"off"}};
  P<IMFAttributes> a;
  check(MFCreateAttributes(&a, 1));
  check(a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
  IMFActivate **list = nullptr;
  UINT count = 0;
  check(MFEnumDeviceSources(a.Get(), &list, &count));
  for (UINT i = 0; i < count; i++) {
    auto str = [&](GUID key) {
      wchar_t *p = nullptr;
      UINT n;
      list[i]->GetAllocatedString(key, &p, &n);
      S s = p ? p : L"";
      CoTaskMemFree(p);
      return s;
    };
    S id = str(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
    if (!id.empty())
      videos.push_back({str(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME), id, usbBox(id)});
    list[i]->Release();
  }
  CoTaskMemFree(list);
  P<IMMDeviceEnumerator> e;
  check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
  P<IMMDeviceCollection> coll;
  check(e->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &coll));
  check(coll->GetCount(&count));
  for (UINT i = 0; i < count; i++) {
    P<IMMDevice> d;
    P<IPropertyStore> prop;
    LPWSTR id = nullptr;
    if (FAILED(coll->Item(i, &d)) || FAILED(d->OpenPropertyStore(STGM_READ, &prop)) ||
        FAILED(d->GetId(&id)))
      continue;
    PROPVARIANT name{}, box{};
    prop->GetValue(PKEY_Device_FriendlyName, &name);
    PROPERTYKEY key = {DEVPKEY_Device_ContainerId.fmtid, DEVPKEY_Device_ContainerId.pid};
    prop->GetValue(key, &box);
    audios.push_back(
        {name.vt == VT_LPWSTR ? name.pwszVal : id, id, box.vt == VT_CLSID ? *box.puuid : GUID{}});
    PropVariantClear(&name);
    PropVariantClear(&box);
    CoTaskMemFree(id);
  }
}
struct Source {
  P<IMFMediaSource> src;
  Source(S id) {
    P<IMFAttributes> a;
    check(MFCreateAttributes(&a, 2));
    check(
        a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID));
    check(a->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, id.c_str()));
    check(MFCreateDeviceSource(a.Get(), &src));
  }
  ~Source() { src->Shutdown(); }
};
constexpr DWORD stream = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
vector<Mode> enumerate(S id) {
  Source src(id);
  P<IMFSourceReader> reader;
  check(MFCreateSourceReaderFromMediaSource(src.src.Get(), nullptr, &reader));
  vector<Mode> result;
  for (DWORD i = 0;; i++) {
    P<IMFMediaType> t;
    HRESULT hr = reader->GetNativeMediaType(stream, i, &t);
    if (hr == MF_E_NO_MORE_TYPES)
      break;
    check(hr);
    result.push_back(mode(t.Get()));
  }
  return result;
}
atomic<bool> quitCapture = false, finished = true;
atomic<int> volume = 50;
atomic<bool> muted = false;
mutex guardData;
HWND win{};
constexpr UINT frameReady = WM_APP + 1;
atomic<bool> pendingPaint{false};
Image latest;
S actual, received, warning, audioMsg, measurement;
struct Measurement {
  double start, first = 0, last = 0;
  int frames = 0;
  bool retry = false, done = false, mismatch = false;
  void add(double t, double target, bool diff) {
    if (done || t < start + 0.75)
      return;
    if (!frames)
      first = t;
    mismatch |= diff;
    frames++;
    last = t;
    if (t - start < 0.75 + (retry ? 8.15 : 3.15) || frames < 2)
      return;
    double fps = (frames - 1) / (last - first);
    bool shortRun = last - first < (retry ? 7.8 : 2.8);
    double delta = target ? abs(fps / target - 1) : 1;
    S text = (retry ? L"再測定  " : L"初回  ") + rate(fps) + L"  " + to_wstring(frames) + L" 枚";
    if (mismatch)
      text += L"  形式差";
    if (shortRun)
      text += L"  時間不足";
    if (delta > 0.05)
      text += L"  fps要確認";
    if (!retry && (delta > 0.01 || shortRun || mismatch)) {
      text += L"  再測定中";
      *this = Measurement{t};
      retry = true;
    } else
      done = true;
    updateText(text);
  }
  static void updateText(S s) {
    lock_guard lock(guardData);
    measurement = s;
  }
};
void update(S &field, S s) {
  lock_guard lock(guardData);
  field = s;
}
struct Callback : IMFSourceReaderCallback {
  atomic<ULONG> refs{1};
  HANDLE ready = CreateEvent(nullptr, FALSE, FALSE, nullptr);
  P<IMFSample> sample;
  HRESULT hr = S_OK;
  DWORD flags = 0;
  double arrival = 0;
  ~Callback() { CloseHandle(ready); }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **p) override {
    if (id == IID_IUnknown || id == __uuidof(IMFSourceReaderCallback)) {
      *p = this;
      AddRef();
      return S_OK;
    }
    *p = nullptr;
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto n = --refs;
    if (!n)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE OnReadSample(HRESULT h, DWORD, DWORD f, LONGLONG, IMFSample *s) override {
    arrival = now();
    hr = h;
    flags = f;
    sample = s;
    SetEvent(ready);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnFlush(DWORD) override { return S_OK; }
  HRESULT STDMETHODCALLTYPE OnEvent(DWORD, IMFMediaEvent *) override { return S_OK; }
};
void session(S id, int index, Mode selected, bool compat) {
  Source src(id);
  P<Callback> cb;
  cb.Attach(new Callback);
  P<IMFAttributes> a;
  check(MFCreateAttributes(&a, 4));
  check(a->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, cb.Get()));
  const GUID lowLatency = {0x9c27891a, 0xed7a, 0x40e1, {0x88, 0xe8, 0xb2, 0x27, 0x27, 0xa0, 0x24, 0xee}};
  a->SetUINT32(lowLatency, TRUE);
  if (compat)
    check(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE));
  P<IMFSourceReader> reader;
  check(MFCreateSourceReaderFromMediaSource(src.src.Get(), a.Get(), &reader));
  P<IMFMediaType> native;
  check(reader->GetNativeMediaType(stream, index, &native));
  auto requested = mode(native.Get());
  if (!selected.same(requested) || selected.fps() != requested.fps())
    throw MF_E_INVALIDMEDIATYPE;
  P<IMFSourceReaderEx> ex;
  reader.As(&ex);
  auto apply = [&] {
    DWORD flags = 0;
    if (!ex || FAILED(ex->SetNativeMediaType(stream, native.Get(), &flags)))
      check(reader->SetCurrentMediaType(stream, nullptr, native.Get()));
    if (compat) {
      P<IMFMediaType> out;
      check(MFCreateMediaType(&out));
      check(out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
      check(out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32));
      check(reader->SetCurrentMediaType(stream, nullptr, out.Get()));
    }
  };
  apply();
  bool deviceDiff = true;
  auto inspect = [&] {
    P<IMFMediaType> t;
    if (FAILED(reader->GetNativeMediaType(stream, MF_SOURCE_READER_CURRENT_TYPE_INDEX, &t))) {
      deviceDiff = true;
      update(actual, L"読み戻し不可");
      return false;
    }
    auto m = mode(t.Get());
    bool diff = !selected.same(m) || abs(m.fps() - selected.fps()) > 0.001;
    deviceDiff = diff;
    update(actual, m.label() + (diff ? L"  設定と相違" : L""));
    return diff;
  };
  bool first = true;
  double start = now(), last = start, base = 0;
  int count = 0;
  S speed = L"計測中";
  Measurement meter{start};
  update(measurement, L"計測準備中");
  unique_ptr<Signal> sig;
  auto read = [&] { check(reader->ReadSample(stream, 0, nullptr, nullptr, nullptr, nullptr)); };
  read();
  while (!quitCapture) {
    if (now() - last >= 3)
      throw HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    if (WaitForSingleObject(cb->ready, 20) != WAIT_OBJECT_0)
      continue;
    check(cb->hr);
    if (cb->flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM))
      throw E_FAIL;
    P<IMFSample> sample = std::move(cb->sample);
    double stamp = cb->arrival;
    if (first) {
      first = false;
      if (inspect()) {
        bool changed = false;
        try {
          apply();
          changed = true;
        } catch (HRESULT) {
          update(warning, L"再適用不可・受信継続");
        }
        inspect();
        if (changed) {
          read();
          continue;
        }
      }
    }
    if (!sig || (cb->flags & (MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED |
                              MF_SOURCE_READERF_NATIVEMEDIATYPECHANGED))) {
      inspect();
      P<IMFMediaType> out;
      check(reader->GetCurrentMediaType(stream, &out));
      sig = make_unique<Signal>(out.Get());
    }
    read();
    if (!sample)
      continue;
    Image image;
    try {
      image = sig->unpack(sample.Get());
    } catch (HRESULT) {
      continue;
    }
    last = now();
    movie::rateN = sig->m.n && sig->m.d ? sig->m.n : selected.n;
    movie::rateD = sig->m.n && sig->m.d ? sig->m.d : selected.d;
    LONGLONG pts = -1;
    sample->GetSampleTime(&pts);
    movie::rec.video(image, stamp, pts);
    meter.add(stamp, selected.fps(),
              deviceDiff || sig->m.w != selected.w || sig->m.h != selected.h ||
                  (selected.direct() && sig->m.sub != selected.sub));
    if (stamp - start >= 0.75) {
      if (!base)
        base = stamp;
      else {
        count++;
        if (stamp - base >= 1) {
          double fps = count / (stamp - base);
          speed = rate(fps);
          if (selected.fps()) {
            double diff = 100 * (fps / selected.fps() - 1);
            wchar_t buf[64];
            swprintf(buf, 64, L"  %+.2f%% %ls", diff, abs(diff) > 5 ? L"要確認" : L"");
            speed += buf;
          }
          base = stamp;
          count = 0;
        }
      }
    }
    lock_guard lock(guardData);
    latest = std::move(image);
    // A slow UI consumes the newest frame, never a backlog of paint requests.
    if (win && !pendingPaint.exchange(true) && !PostMessage(win, frameReady, 0, 0))
      pendingPaint = false;
    received = sig->m.label(false) + L"  " + speed +
               (sig->m.same(selected)                              ? L""
                : sig->m.w != selected.w || sig->m.h != selected.h ? L"  寸法差"
                                                                   : L"  形式変換");
  }
}
atomic<unsigned> rendered{0};
void sound(S id) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  try {
    P<IMMDeviceEnumerator> e;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
    P<IMMDevice> in, out;
    check(e->GetDevice(id.c_str(), &in));
    check(e->GetDefaultAudioEndpoint(eRender, eConsole, &out));
    P<IAudioClient> capture, render;
    check(in->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)capture.GetAddressOf()));
    check(out->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)render.GetAddressOf()));
    WAVEFORMATEX *raw = nullptr;
    check(capture->GetMixFormat(&raw));
    unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> fmt(raw, CoTaskMemFree);
    DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    WAVEFORMATEX recordFormat{WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0};
    bool converted = SUCCEEDED(
        capture->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 300000, 0, &recordFormat, nullptr));
    if (converted)
      raw = &recordFormat;
    else {
      capture.Reset();
      check(in->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)capture.GetAddressOf()));
      check(capture->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 300000, 0, raw, nullptr));
    }
    check(render->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 500000, 0, raw, nullptr));
    P<IAudioCaptureClient> c;
    P<IAudioRenderClient> r;
    P<IAudioStreamVolume> vol;
    check(capture->GetService(IID_PPV_ARGS(&c)));
    check(render->GetService(IID_PPV_ARGS(&r)));
    check(render->GetService(IID_PPV_ARGS(&vol)));
    UINT size, channels;
    check(render->GetBufferSize(&size));
    check(vol->GetChannelCount(&channels));
    check(capture->Start());
    movie::audioReady = converted;
    bool started = false;
    int previous = -1;
    while (!quitCapture) {
      int gain = muted ? 0 : volume.load();
      if (gain != previous) {
        for (UINT i = 0; i < channels; i++)
          check(vol->SetChannelVolume(i, gain / 100.f));
        previous = gain;
      }
      UINT n, pad;
      BYTE *data, *dest;
      DWORD f;
      check(c->GetNextPacketSize(&n));
      if (!n) {
        Sleep(2);
        continue;
      }
      UINT64 stamp = 0;
      check(c->GetBuffer(&data, &n, &f, nullptr, &stamp));
      if (converted)
        movie::rec.sound(f & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr : data, n,
                         (f & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) || !stamp ? now() - double(n) / 48000
                                                                             : stamp / 1e7);
      check(render->GetCurrentPadding(&pad));
      if (pad + n <= size && pad < raw->nSamplesPerSec / 40) {
        check(r->GetBuffer(n, &dest));
        if (!(f & AUDCLNT_BUFFERFLAGS_SILENT))
          memcpy(dest, data, n * raw->nBlockAlign);
        check(r->ReleaseBuffer(n, f & AUDCLNT_BUFFERFLAGS_SILENT));
        if (!started) {
          check(render->Start());
          started = true;
        }
        rendered += n;
      }
      check(c->ReleaseBuffer(n));
    }
  } catch (HRESULT hr) {
    if (movie::rec.active)
      movie::rec.finish(L"音声入力停止");
    update(audioMsg, L"音声停止・入力と権限を確認" + error(hr));
  }
  movie::audioReady = false;
  CoUninitialize();
}
thread worker;
void run(S id, int index, Mode selected, S audio) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  thread play;
  if (audio != L"off")
    play = thread(sound, audio);
  try {
    if (selected.direct()) {
      try {
        session(id, index, selected, false);
      } catch (HRESULT hr) {
        if (movie::rec.active)
          movie::rec.finish(L"映像入力停止");
        if (hr == E_ACCESSDENIED || quitCapture)
          throw;
        update(warning, L"互換出力へ再試行" + error(hr));
        session(id, index, selected, true);
      }
    } else {
      try {
        session(id, index, selected, true);
      } catch (HRESULT hr) {
        if (movie::rec.active)
          movie::rec.finish(L"映像入力停止");
        if (hr != HRESULT_FROM_WIN32(ERROR_TIMEOUT) || quitCapture)
          throw;
        update(warning, L"互換出力で設定を再適用");
        session(id, index, selected, true);
      }
    }
  } catch (HRESULT hr) {
    if (!quitCapture)
      update(warning, L"映像停止・接続、競合、権限を確認して再検出" + error(hr));
  }
  if (movie::rec.active && !movie::rec.stop)
    movie::rec.finish(L"映像入力停止");
  quitCapture = true;
  if (play.joinable())
    play.join();
  CoUninitialize();
  finished = true;
}
HWND controls[32]{};
enum {
  Video = 1,
  Load,
  Format,
  Refresh,
  Audio,
  Mute,
  Volume,
  Start,
  Save,
  Full,
  Aspect,
  VLabel,
  ALabel,
  Ratio,
  Panel,
  RangeLabel,
  RangeChoice,
  Record,
  Codec,
  Quality,
  Duration,
  Custom,
  Plus15,
  Plus30,
  Unlimited,
  PickFolder,
  DefaultFolder
};
HFONT font;
HBRUSH dark;
S ini;
bool test = false, running = false, hidden = false, full = false, closing = false, explicitAudio = false;
RECT original;
int panelHeight = 340;
P<ID2D1Factory> factory;
P<ID2D1HwndRenderTarget> target;
P<ID2D1Bitmap> bitmap;
Image shown;
S get(const wchar_t *key, S def = L"") {
  wchar_t buf[4096];
  GetPrivateProfileStringW(L"monitor", key, def.c_str(), buf, 4096, ini.c_str());
  return buf;
}
bool set(const wchar_t *key, S value) {
  return WritePrivateProfileStringW(L"monitor", key, value.c_str(), ini.c_str());
}
int sel(int i) { return int(SendMessage(controls[i], CB_GETCURSEL, 0, 0)); }
void choose(int i, int n) { SendMessage(controls[i], CB_SETCURSEL, n, 0); }
void add(int i, S s) { SendMessage(controls[i], CB_ADDSTRING, 0, (LPARAM)s.c_str()); }
void layout();
#include "movie-ui.h"
void remember() {
  bool ok = set(L"aspect", to_wstring(sel(Aspect))) && set(L"volume", to_wstring(volume.load())) &&
            set(L"mute", muted ? L"1" : L"0");
  if (!ok)
    update(warning, L"設定を保存できません");
}
void enable() {
  for (int i : {Video, Load, Format, Refresh, Audio})
    EnableWindow(controls[i], !running);
  EnableWindow(controls[Load], !running && sel(Video) > 0);
  EnableWindow(controls[Format], !running && (sel(Video) == 0 || !modes.empty()));
  EnableWindow(controls[Audio], !running && sel(Video) > 0);
  EnableWindow(controls[Start], running || sel(Format) >= 0);
  SetWindowText(controls[Start], running ? L"停止" : L"開始");
}
void input() {
  SendMessage(controls[Format], CB_RESETCONTENT, 0, 0);
  modes.clear();
  choose(Audio, 0);
  int v = sel(Video);
  explicitAudio = false;
  if (v == 0) {
    add(Format, L"1920×1080  RGB32  カラーバー");
    add(Format, L"1920×1080  RGB32  黒・白の階調");
    choose(Format, 0);
  } else if (v > 0) {
    S saved = get(L"audio");
    explicitAudio = !saved.empty();
    int match = 0, num = 0;
    for (int i = 1; i < int(audios.size()); i++) {
      if (!saved.empty() && saved == audios[i].id)
        choose(Audio, i);
      const GUID computer = {0, 0, 0, {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
      if (videos[v].box != computer && videos[v].box != GUID_NULL && videos[v].box == audios[i].box) {
        match = i;
        num++;
      }
    }
    if (saved.empty() && num == 1)
      choose(Audio, match);
  }
  warning = v > 0 ? L"「形式取得」で選択した映像入力にアクセスします" : L"開始でカラーバーを表示";
  measurement = actual = received = audioMsg = L"";
  enable();
}
void refresh() {
  S msg;
  if (!test) {
    try {
      devices();
    } catch (HRESULT h) {
      msg = L"再検出に失敗" + error(h);
    }
  } else {
    videos = {{L"合成テスト", L"bars"}};
    audios = {{L"なし", L"off"}};
  }
  for (int i : {Video, Audio})
    SendMessage(controls[i], CB_RESETCONTENT, 0, 0);
  int v = 0;
  S prev = get(L"video");
  for (auto &d : videos) {
    if (prev == d.id)
      v = int(&d - videos.data());
    add(Video, d.name);
  }
  for (auto &d : audios)
    add(Audio, d.name);
  choose(Video, v);
  input();
  if (!msg.empty())
    warning = msg;
}
void loadModes() {
  input();
  int v = sel(Video);
  if (v <= 0)
    return;
  try {
    modes = enumerate(videos[v].id);
    int pick = 0;
    S prev = get(L"format");
    for (int i = 0; i < int(modes.size()); i++) {
      S name = L"#" + to_wstring(i + 1) + L"  " + modes[i].label();
      add(Format, name);
      if (name == prev)
        pick = i;
    }
    choose(Format, pick);
    warning = modes.empty() ? L"形式なし・再検出してください" : L"入力と音声を確認して開始";
  } catch (HRESULT h) {
    warning = L"形式取得失敗・競合、権限、接続を確認して再検出" + error(h);
  }
  enable();
}
void toggle() {
  if (running) {
    if (movie::rec.active)
      movie::rec.finish();
    quitCapture = true;
    if (!finished) {
      update(warning, L"停止中");
      EnableWindow(controls[Start], FALSE);
      return;
    }
    if (worker.joinable())
      worker.join();
    running = false;
    latest.reset();
    actual.clear();
    received.clear();
    audioMsg.clear();
    measurement.clear();
    warning = L"停止中";
  } else {
    int v = sel(Video), i = sel(Format), a = sel(Audio);
    if (i < 0 || v < 0 || a < 0)
      return;
    measurement = warning = audioMsg = received = actual = L"";
    running = true;
    if (!set(L"video", videos[v].id))
      warning = L"設定保存失敗";
    if (!v) {
      latest = bars(i == 1);
      actual = L"合成テスト（機器なし）";
      received = L"1920×1080  RGB32  静止画";
    } else {
      if (!set(L"format", L"#" + to_wstring(i + 1) + L"  " + modes[i].label()))
        warning = L"設定保存失敗";
      if (explicitAudio && a > 0)
        set(L"audio", audios[a].id);
      quitCapture = false;
      finished = false;
      worker = thread(run, videos[v].id, i, modes[i], audios[a].id);
    }
  }
  enable();
}
void save() {
  Image shot;
  {
    lock_guard lock(guardData);
    shot = latest;
  }
  if (!shot) {
    update(warning, L"保存できるフレームがありません");
    return;
  }
  wchar_t file[1024] = L"UVC Monitor.png";
  OPENFILENAME of{sizeof of};
  of.hwndOwner = win;
  of.lpstrFile = file;
  of.nMaxFile = 1024;
  of.lpstrFilter = L"PNG\0*.png\0";
  of.lpstrDefExt = L"png";
  of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (GetSaveFileName(&of)) {
    try {
      png(shot, file);
      update(warning, L"PNG保存完了");
    } catch (HRESULT h) {
      MessageBox(win, (L"PNG保存失敗" + error(h)).c_str(), L"UVC Monitor", MB_ICONERROR);
    }
  } else if (CommDlgExtendedError())
    update(warning, L"保存ダイアログを開けません");
}
HWND view;
void layout() {
  RECT r;
  GetClientRect(win, &r);
  int y = r.bottom - panelHeight;
  MoveWindow(view, 0, 0, r.right, hidden ? r.bottom : max(0, y), TRUE);
  auto pos = [&](int i, int x, int row, int width) {
    bool visible = !hidden;
    if (i == Custom)
      visible = visible && sel(Duration) == 6 && !movie::rec.active;
    if (i == Plus15 || i == Plus30 || i == Unlimited)
      visible = visible && movie::rec.active;
    if (i == Duration)
      visible = visible && !movie::rec.active;
    ShowWindow(controls[i], visible ? SW_SHOW : SW_HIDE);
    MoveWindow(controls[i], x, y + row * 36 + 8, width,
               (i == Video || i == Format || i == Audio || i == Aspect || i == RangeChoice ||
                i == Codec || i == Quality || i == Duration)
                   ? 360
                   : 28,
               TRUE);
  };
  int w = r.right;
  pos(VLabel, 12, 0, 44);
  pos(Video, 58, 0, w - 626);
  pos(Load, w - 560, 0, 94);
  pos(Format, w - 458, 0, 344);
  pos(Refresh, w - 106, 0, 94);
  pos(ALabel, 12, 1, 44);
  pos(Audio, 58, 1, w - 655);
  pos(Mute, w - 590, 1, 66);
  pos(Volume, w - 520, 1, 140);
  pos(Start, w - 372, 1, 84);
  pos(Save, w - 280, 1, 92);
  pos(Full, w - 180, 1, 78);
  pos(Panel, w - 94, 1, 82);
  pos(Ratio, w - 235, 2, 68);
  pos(Aspect, w - 162, 2, 150);
  pos(RangeLabel, w - 290, 3, 92);
  pos(RangeChoice, w - 198, 3, 186);
  pos(Record, 12, 6, 108);
  pos(Codec, 130, 6, 103);
  pos(Quality, 242, 6, 96);
  pos(Duration, 347, 6, 124);
  pos(Custom, 480, 6, 74);
  pos(Plus15, 347, 6, 78);
  pos(Plus30, 434, 6, 78);
  pos(Unlimited, 521, 6, 100);
  pos(PickFolder, w - 244, 6, 100);
  pos(DefaultFolder, w - 135, 6, 123);
  InvalidateRect(win, nullptr, FALSE);
}
void fullscreen() {
  full = !full;
  if (full) {
    GetWindowRect(win, &original);
    hidden = true;
  } else
    hidden = false;
  MONITORINFO m{sizeof m};
  GetMonitorInfo(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m);
  RECT r = full ? m.rcMonitor : original;
  SetWindowLong(win, GWL_STYLE, WS_VISIBLE | WS_CLIPCHILDREN | (full ? WS_POPUP : WS_OVERLAPPEDWINDOW));
  SetWindowPos(win, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
               SWP_NOZORDER | SWP_FRAMECHANGED);
  SetWindowText(controls[Full], full ? L"戻す" : L"全画面");
  layout();
}
D2D1_RECT_F fit(float w, float h, float ratio) {
  float x = min(w, h * ratio), y = x / ratio;
  return {(w - x) / 2, (h - y) / 2, (w + x) / 2, (h + y) / 2};
}
void draw(HWND view) {
  RECT r;
  GetClientRect(view, &r);
  if (!r.right || !r.bottom)
    return;
  Image f;
  {
    lock_guard lock(guardData);
    f = latest;
  }
  auto size = D2D1::SizeU(r.right, r.bottom);
  if (!target) {
    auto props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = 96;
    check(factory->CreateHwndRenderTarget(
        props, D2D1::HwndRenderTargetProperties(view, size, D2D1_PRESENT_OPTIONS_IMMEDIATELY), &target));
  }
  if (target->GetPixelSize().width != size.width || target->GetPixelSize().height != size.height)
    check(target->Resize(size));
  if (f && shown != f) {
    if (!bitmap || !shown || shown->w != f->w || shown->h != f->h) {
      bitmap.Reset();
      check(target->CreateBitmap(
          D2D1::SizeU(f->w, f->h),
          D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE)),
          &bitmap));
    }
    check(bitmap->CopyFromMemory(nullptr, f->pixels.data(), f->w * 4));
  }
  shown = f;
  target->BeginDraw();
  target->Clear(D2D1::ColorF(0u));
  if (f) {
    int a = sel(Aspect);
    target->DrawBitmap(bitmap.Get(), fit(r.right, r.bottom,
                                         a == 1   ? 16.f / 9
                                         : a == 2 ? 4.f / 3
                                                  : float(f->w) / f->h));
  }
  check(target->EndDraw());
}
LRESULT CALLBACK display(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_LBUTTONDBLCLK) {
    hidden = !hidden;
    layout();
    return 0;
  }
  if (m == WM_PAINT) {
    PAINTSTRUCT ps;
    BeginPaint(h, &ps);
    try {
      draw(h);
    } catch (HRESULT hr) {
      bitmap.Reset();
      target.Reset();
      shown.reset();
      update(warning, L"描画失敗" + error(hr));
    }
    EndPaint(h, &ps);
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
void createUI() {
  auto addControl = [](int id, const wchar_t *type, const wchar_t *title, DWORD style) {
    HWND c = CreateWindow(type, title, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, win,
                          (HMENU)(INT_PTR)id, nullptr, nullptr);
    controls[id] = c;
    SendMessage(c, WM_SETFONT, (WPARAM)font, TRUE);
  };
  view = CreateWindow(L"UVCPicture", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, win, nullptr, nullptr,
                      nullptr);
  for (int i : {Video, Format, Audio, Aspect, RangeChoice, Codec, Quality, Duration})
    addControl(i, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL);
  for (int i : {Video, Audio, Format})
    SendMessage(controls[i], CB_SETDROPPEDWIDTH, 550, 0);
  addControl(VLabel, L"STATIC", L"映像", SS_CENTERIMAGE);
  addControl(ALabel, L"STATIC", L"音声", SS_CENTERIMAGE);
  addControl(Ratio, L"STATIC", L"縦横比", SS_CENTERIMAGE);
  addControl(Load, L"BUTTON", L"形式取得", 0);
  addControl(Refresh, L"BUTTON", L"再検出", 0);
  addControl(Mute, L"BUTTON", L"消音", BS_AUTOCHECKBOX);
  addControl(Volume, TRACKBAR_CLASS, L"", TBS_NOTICKS);
  addControl(Start, L"BUTTON", L"開始", 0);
  addControl(Save, L"BUTTON", L"PNG保存", 0);
  addControl(Record, L"BUTTON", L"録画開始", 0);
  addControl(Custom, L"EDIT", L"", ES_NUMBER | ES_CENTER | WS_BORDER);
  addControl(Plus15, L"BUTTON", L"+15分", 0);
  addControl(Plus30, L"BUTTON", L"+30分", 0);
  addControl(Unlimited, L"BUTTON", L"制限解除", 0);
  addControl(PickFolder, L"BUTTON", L"保存先を選択", 0);
  addControl(DefaultFolder, L"BUTTON", L"ビデオに戻す", 0);
  addControl(Full, L"BUTTON", L"全画面", 0);
  addControl(Panel, L"BUTTON", L"隠す", 0);
  addControl(RangeLabel, L"STATIC", L"入力レンジ", SS_CENTERIMAGE);
  add(RangeChoice, L"自動");
  add(RangeChoice, L"フル (0–255)");
  add(RangeChoice, L"リミテッド (16–235)");
  rangeMode = clamp(_wtoi(get(L"inputRange").c_str()), 0, 2);
  choose(RangeChoice, rangeMode.load());
  add(Aspect, L"入力のまま");
  add(Aspect, L"16:9");
  add(Aspect, L"4:3");
  choose(Aspect, clamp(_wtoi(get(L"aspect").c_str()), 0, 2));
  volume = clamp(_wtoi(get(L"volume", L"50").c_str()), 0, 100);
  SendMessage(controls[Volume], TBM_SETPOS, TRUE, volume.load());
  muted = get(L"mute") == L"1";
  SendMessage(controls[Mute], BM_SETCHECK, muted, 0);
  refresh();
  film::configure();
  layout();
  SetTimer(win, 1, 16, nullptr);
}
void status(HDC dc) {
  RECT r;
  GetClientRect(win, &r);
  r.top = r.bottom - panelHeight;
  FillRect(dc, &r, dark);
  SelectObject(dc, font);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(235, 235, 235));
  wchar_t label[512]{};
  GetWindowText(controls[Format], label, 512);
  int y = r.top + 82;
  auto line = [&](S s, int right) {
    RECT b{14, y, right, y + 25};
    DrawText(dc, s.c_str(), -1, &b, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    y += 25;
  };
  line(S(L"設定    ") + label, r.right - 250);
  lock_guard lock(guardData);
  line(L"機器    " + (actual.empty() ? L"—" : actual), r.right - 300);
  y += 15;
  line(L"実測    " + (received.empty() ? L"—" : received) +
           (latest ? L"    " + latest->levels.label() : L""),
       r.right - 10);
  line(L"計測    " + (measurement.empty() ? L"—" : measurement), r.right - 10);
  SetTextColor(dc, RGB(255, 206, 128));
  line(warning + L"   " + audioMsg, r.right - 10);
  film::drawStatus(dc, r);
}
LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
  case WM_CREATE:
    win = h;
    createUI();
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)l)->ptMinTrackSize = {900, 480};
    return 0;
  case WM_SIZE:
    if (view)
      layout();
    return 0;
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLORBTN:
    SetTextColor((HDC)w, RGB(245, 245, 245));
    SetBkColor((HDC)w, RGB(32, 32, 32));
    return (LRESULT)dark;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT: {
    PAINTSTRUCT p;
    BeginPaint(h, &p);
    if (!hidden)
      status(p.hdc);
    EndPaint(h, &p);
    return 0;
  }
  case frameReady:
    pendingPaint = false;
    InvalidateRect(view, nullptr, FALSE);
    return 0;
  case WM_TIMER: {
    static double poll = 0;
    if (now() > poll) {
      poll = now() + .2;
      film::tick();
    }
    if (closing && !worker.joinable() && !movie::rec.active) {
      DestroyWindow(h);
      return 0;
    }
    if (worker.joinable() && finished) {
      worker.join();
      running = false;
      latest.reset();
      enable();
      if (!closing && hidden && !warning.empty()) {
        hidden = false;
        layout();
      }
      if (closing && !movie::rec.active) {
        DestroyWindow(h);
        return 0;
      }
    }
    {
      lock_guard lock(guardData);
      if (shown != latest)
        InvalidateRect(view, nullptr, FALSE);
    }
    static ULONGLONG prev = 0;
    if (!hidden && GetTickCount64() - prev >= 200) {
      prev = GetTickCount64();
      S accessible;
      {
        lock_guard lock(guardData);
        accessible =
            actual + L" / " + received + L" / " + measurement + L" / " + warning + L" / " + audioMsg;
      }
      SetWindowText(view, accessible.c_str());
      InvalidateRect(win, nullptr, FALSE);
    }
    return 0;
  }
  case WM_HSCROLL:
    volume = int(SendMessage(controls[Volume], TBM_GETPOS, 0, 0));
    remember();
    return 0;
  case WM_COMMAND: {
    if (closing)
      return 0;
    int id = LOWORD(w);
    if (id == Custom && HIWORD(w) == EN_CHANGE)
      film::changed(id);
    if (HIWORD(w) == CBN_SELCHANGE) {
      film::changed(id);
      if (id == Video && !running)
        input();
      if (id == Audio && !running && sel(Audio) >= 0) {
        explicitAudio = true;
        if (!set(L"audio", audios[sel(Audio)].id))
          warning = L"音声設定保存失敗";
      }
      if (id == RangeChoice && sel(RangeChoice) >= 0) {
        rangeMode = sel(RangeChoice);
        if (!set(L"inputRange", to_wstring(rangeMode.load())))
          update(warning, L"レンジ設定保存失敗");
        if (running && sel(Video) == 0) {
          latest = bars(sel(Format) == 1);
          InvalidateRect(view, nullptr, FALSE);
        }
      }
      if (id == Aspect) {
        remember();
        InvalidateRect(view, nullptr, FALSE);
      }
    } else if (HIWORD(w) == BN_CLICKED) {
      switch (id) {
      case Record:
        film::toggleRecord();
        break;
      case Plus15:
        movie::rec.extend(15);
        film::nextPoll = 0;
        break;
      case Plus30:
        movie::rec.extend(30);
        film::nextPoll = 0;
        break;
      case Unlimited:
        movie::rec.extend(0);
        film::nextPoll = 0;
        break;
      case PickFolder:
        film::folderChoice(false);
        break;
      case DefaultFolder:
        film::folderChoice(true);
        break;
      case Start:
        toggle();
        film::nextPoll = 0;
        break;
      case Load:
        if (!running)
          loadModes();
        break;
      case Refresh:
        if (!running)
          refresh();
        break;
      case Save:
        save();
        break;
      case Mute:
        muted = SendMessage(controls[Mute], BM_GETCHECK, 0, 0) == BST_CHECKED;
        remember();
        break;
      case Full:
        fullscreen();
        break;
      case Panel:
        hidden = !hidden;
        layout();
        break;
      }
    }
    InvalidateRect(win, nullptr, FALSE);
    return 0;
  }
  case WM_CLOSE:
    if (movie::rec.active && hidden) {
      hidden = false;
      layout();
    }
    if (movie::rec.active)
      movie::rec.finish();
    if (worker.joinable() || movie::rec.active) {
      closing = true;
      quitCapture = true;
    } else
      DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProc(h, msg, w, l);
}
#define expect(ok)                                                                                      \
  do {                                                                                                  \
    if (!(ok))                                                                                          \
      throw HRESULT(0x80040000 + __LINE__);                                                             \
  } while (false)
void selftest() {
  Measurement m{0};
  for (int i = 0; i < 240; i++)
    m.add(i / 60., 60, false);
  expect(m.done && !m.retry);
  Measurement n{0};
  for (int i = 0; i < 750; i++)
    n.add(i / 55., 60, false);
  expect(n.done && n.retry);
  SendMessage(win, WM_COMMAND, Start, 0);
  draw(view);
  expect(running && latest && shown == latest);
  auto snap = latest;
  expect(snap->w == 1920 && snap->h == 1080 && snap->pixels[240] == 0xffff00);
  fullscreen();
  draw(view);
  expect(full && hidden);
  SendMessage(view, WM_LBUTTONDBLCLK, 0, 0);
  expect(!hidden);
  expect(sel(Audio) == 0 && get(L"video") == L"bars");
  SendMessage(controls[Volume], TBM_SETPOS, TRUE, 23);
  SendMessage(win, WM_HSCROLL, 0, 0);
  SendMessage(controls[Mute], BM_SETCHECK, BST_CHECKED, 0);
  SendMessage(win, WM_COMMAND, Mute, 0);
  expect(volume == 23 && muted && get(L"volume") == L"23" && get(L"mute") == L"1");
  choose(Aspect, 1);
  draw(view);
  expect(fit(1600, 1200, 16.f / 9).top == 150);
  choose(Aspect, 2);
  remember();
  expect(get(L"aspect") == L"2" && fit(1920, 1080, 4.f / 3).left == 240);
  fullscreen();
  expect(!full);
  toggle();
  expect(!latest);
  bool failed = false;
  try {
    png(snap, L"?:\\invalid.png");
  } catch (HRESULT) {
    failed = true;
  }
  expect(failed);
  toggle();
  expect(running);
  png(snap, L"bars.png");
  toggle();
  auto switchRange = [](int choice) {
    choose(RangeChoice, choice);
    SendMessage(win, WM_COMMAND, MAKEWPARAM(RangeChoice, CBN_SELCHANGE), 0);
    expect(get(L"inputRange") == to_wstring(choice));
  };
  choose(Format, 1);
  expect(sel(Format) == 1);
  toggle();
  switchRange(FullRange);
  auto originalRamp = latest;
  expect(originalRamp->pixels[360] == 0x101010 && originalRamp->pixels[1440] == 0xebebeb);
  switchRange(LimitedRange);
  expect(latest->pixels[360] == 0 && latest->pixels[1440] == 0xffffff &&
         latest->pixels[480] == 0x010101);
  png(originalRamp, L"full.png");
  png(latest, L"limited.png");
  switchRange(Automatic);
  expect(latest->pixels == originalRamp->pixels);
  toggle();
  for (auto sub : {MFVideoFormat_NV12, MFVideoFormat_YUY2, MFVideoFormat_UYVY, MFVideoFormat_RGB32}) {
    P<IMFMediaType> t;
    check(MFCreateMediaType(&t));
    t->SetGUID(MF_MT_SUBTYPE, sub);
    MFSetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, 2, 2);
    bool rgb = sub == MFVideoFormat_RGB32;
    t->SetUINT32(MF_MT_DEFAULT_STRIDE, rgb ? -12 : 8);
    P<IMFSample> s;
    check(MFCreateSample(&s));
    P<IMFMediaBuffer> b;
    check(MFCreateMemoryBuffer(24, &b));
    BYTE *p;
    check(b->Lock(&p, nullptr, nullptr));
    memset(p, 128, 24);
    if (rgb) {
      memset(p, 0, 8);
      memset(p + 12, 255, 8);
    } else {
      int offset = sub == MFVideoFormat_UYVY;
      p[offset] = 235;
      if (sub == MFVideoFormat_NV12)
        p[8] = p[9] = 128;
      else
        p[8 + offset] = 16;
    }
    b->Unlock();
    b->SetCurrentLength(24);
    s->AddBuffer(b.Get());
    auto f = Signal(t.Get()).unpack(s.Get());
    expect(f->levels.full == rgb);
    expect((f->pixels[0] & 0xffffff) == 0xffffff);
    if (sub != MFVideoFormat_NV12)
      expect(!(f->pixels[2] & 0xffffff));
    if (rgb) {
      check(b->Lock(&p, nullptr, nullptr));
      memset(p + 12, 235, 8);
      b->Unlock();
    }
    for (auto tag : {MFNominalRange_0_255, MFNominalRange_16_235}) {
      t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, tag);
      Signal sig(t.Get());
      for (int choice : {Automatic, FullRange, LimitedRange}) {
        rangeMode = choice;
        auto shot = sig.unpack(s.Get());
        bool fullCode = choice == Automatic ? tag == MFNominalRange_0_255 : choice == FullRange;
        expect((shot->pixels[0] & 0xffffff) == (fullCode ? 0xebebeb : 0xffffff));
      }
      rangeMode = Automatic;
    }
  }
}
#include "movie-test.h"
#include "safety-test.h"
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR args, int) {
  bool movies = S(args) == L"--movie-test";
  bool minute = S(args) == L"--minute-test", restore = S(args) == L"--restore-test";
  bool legacy = S(args) == L"--legacy-test";
  bool safety = legacy || minute || restore || S(args) == L"--safety-test";
  test = safety || movies || S(args) == L"--self-test";
  SetProcessDPIAware();
  InitCommonControls();
  HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  if (FAILED(hr))
    return 1;
  try {
    check(MFStartup(MF_VERSION));
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    wchar_t path[MAX_PATH]{};
    if (test) {
      GetCurrentDirectory(MAX_PATH, path);
      ini = S(path) + L"\\test.ini";
    } else {
      if (S(args) == L"--portable") {
        DWORD len = GetModuleFileName(nullptr, path, MAX_PATH);
        if (!len || len >= MAX_PATH)
          throw E_FAIL;
        auto slash = wcsrchr(path, L'\\');
        if (!slash)
          throw E_FAIL;
        *slash = 0;
      } else
        check(SHGetFolderPath(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path));
      ini = S(path) + L"\\UVCMonitor.ini";
    }
    // Create new profiles as UTF-16 so mode labels survive any Windows locale.
    HANDLE profile =
        CreateFile(ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (profile != INVALID_HANDLE_VALUE) {
      WORD bom = 0xfeff;
      DWORD written;
      WriteFile(profile, &bom, sizeof bom, &written, nullptr);
      CloseHandle(profile);
    }
    dark = CreateSolidBrush(RGB(32, 32, 32));
    font = CreateFont(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                      L"Yu Gothic UI");
    WNDCLASSEX c{sizeof(WNDCLASSEX)};
    c.hInstance = instance;
    c.lpfnWndProc = display;
    c.style = CS_DBLCLKS;
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);
    c.lpszClassName = L"UVCPicture";
    RegisterClassEx(&c);
    auto icon = [&](int width, int height) {
      return static_cast<HICON>(LoadImage(instance, MAKEINTRESOURCE(101), IMAGE_ICON,
                                          GetSystemMetrics(width), GetSystemMetrics(height), LR_SHARED));
    };
    c.hIcon = icon(SM_CXICON, SM_CYICON);
    c.hIconSm = icon(SM_CXSMICON, SM_CYSMICON);
    c.lpfnWndProc = proc;
    c.lpszClassName = L"UVCMonitor";
    RegisterClassEx(&c);
    expect(CreateWindow(c.lpszClassName, L"UVC Monitor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                        CW_USEDEFAULT, CW_USEDEFAULT, 1120, 760, nullptr, nullptr, instance,
                        nullptr) != nullptr);
    SendMessage(win, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(c.hIcon));
    SendMessage(win, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(c.hIconSm));
    ShowWindow(win, SW_SHOW);
    UpdateWindow(win);
    if (test) {
      if (movies)
        movieTest();
      else {
        if (legacy) {
          expect(!film::issue.empty() && film::expected.empty());
        } else if (safety)
          safetyTest(minute, restore);
        else
          selftest();
        DestroyWindow(win);
      }
    }
    MSG m;
    while (GetMessage(&m, nullptr, 0, 0) > 0) {
      if (m.message == WM_KEYDOWN) {
        if (m.wParam == VK_ESCAPE && (full || hidden)) {
          if (full)
            fullscreen();
          else {
            hidden = false;
            layout();
          }
          continue;
        }
        bool ctrl = GetKeyState(VK_CONTROL) < 0;
        int id = m.wParam == VK_F11      ? Full
                 : !ctrl                 ? 0
                 : m.wParam == VK_RETURN ? Start
                 : m.wParam == 'I'       ? Panel
                 : m.wParam == 'S'       ? Save
                                         : 0;
        if (ctrl && m.wParam == 'R')
          id = Record;
        if (id) {
          if (!(m.lParam & (1 << 30)))
            SendMessage(win, WM_COMMAND, id, 0);
          continue;
        }
      }
      TranslateMessage(&m);
      DispatchMessage(&m);
    }
  } catch (HRESULT h) {
    hr = h;
    if (!test)
      MessageBox(nullptr, (L"初期化失敗・Media Foundation を確認" + error(h)).c_str(), L"UVC Monitor",
                 MB_ICONERROR);
  }
  bitmap.Reset();
  target.Reset();
  factory.Reset();
  MFShutdown();
  CoUninitialize();
  return FAILED(hr) ? int(hr) : 0;
}
