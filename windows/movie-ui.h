#pragma once
namespace film {
using movie::rec;
S folder, notice, storage, issue;
bool red = false, init = false;
DWORD expectedDisk = 0;
double nextPoll = 0, permissionCheck = 0;
S videosPath() {
  PWSTR path = nullptr;
  if (FAILED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &path)))
    return {};
  S s = path;
  CoTaskMemFree(path);
  return s;
}
S clockText(double seconds) {
  int value = int(max(0., seconds));
  wchar_t buf[64];
  swprintf(buf, 64, L"%02d:%02d:%02d", value / 3600, value / 60 % 60, value % 60);
  return buf;
}
int minutes() {
  static const int values[] = {0, 15, 30, 60, 120, 180};
  int index = sel(Duration);
  if (index >= 0 && index < 6)
    return values[index];
  BOOL valid = FALSE;
  UINT n = GetDlgItemInt(win, Custom, &valid, FALSE);
  return valid && n > 0 && n <= 10080 ? int(n) : -1;
}
movie::Plan plan() {
  movie::Plan p;
  p.folder = folder;
  p.hevc = sel(Codec) == 1;
  p.quality = clamp(sel(Quality), 0, 2);
  p.seconds = minutes() * 60;
  p.audio = sel(Video) > 0 && sel(Audio) > 0;
  Image f;
  {
    lock_guard lock(guardData);
    f = latest;
  }
  if (sel(Video) == 0)
    p.synthetic = f;
  else if (f) {
    p.n = movie::rateN.load();
    p.d = movie::rateD.load();
  } else if (sel(Format) >= 0 && sel(Format) < int(modes.size())) {
    auto m = modes[sel(Format)];
    p.width = m.w;
    p.height = m.h;
    p.n = m.n;
    p.d = m.d;
  }
  if (f) {
    p.width = f->w;
    p.height = f->h;
  }
  return p;
}
void refreshSpace(bool force = false) {
  if (!init || (!force && now() < nextPoll))
    return;
  nextPoll = now() + 2;
  auto p = rec.active ? rec.plan : plan();
  issue.clear();
  storage.clear();
  if (!p.n || !p.d || !p.width || !p.height || (p.width | p.height) & 1) {
    issue = L"録画には偶数の寸法と有効なfpsが必要です";
    return;
  }
  bool verify = !rec.active && (force || now() >= permissionCheck);
  auto s = movie::inspect(p, false);
  if (verify && s.reason.empty() && (!expectedDisk || s.serial == expectedDisk))
    s = movie::inspect(p, true);
  if (!verify && !rec.active && !s.reason.empty())
    permissionCheck = 0;
  if (verify)
    permissionCheck = s.reason.empty() ? now() + 30 : 0;
  issue = s.reason;
  if (issue.empty() && expectedDisk && s.serial != expectedDisk)
    issue = L"録画先ディスクが異なります・再選択してください";
  if (issue.empty() && !expectedDisk && s.serial) {
    expectedDisk = s.serial;
    set(L"diskId", to_wstring(s.serial));
  }
  if (issue.empty() && p.seconds < 0)
    issue = L"録画時間は1～10080分で指定してください";
  if (issue.empty() && p.audio && running && !movie::audioReady && !rec.active)
    issue = L"録音入力を確認、または停止して音声「なし」を選択";
  if (issue.empty()) {
    double duration = rec.active ? rec.limit.load() : p.seconds;
    wchar_t text[192];
    swprintf(text, 192, L"約 %.1f Mbps    %.2f GB / %ls    空き 約 %ls", p.bits() / 1e6,
             p.bits() * (duration > 0 ? duration : 3600) / 8e9, duration > 0 ? L"指定時間" : L"時",
             clockText(s.available * 8 / p.bits()).c_str());
    storage = text;
  }
}
void folderChoice(bool reset) {
  if (rec.active)
    return;
  S next;
  if (reset)
    next = videosPath();
  else {
    P<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&dialog)))) {
      notice = L"フォルダー選択失敗";
      red = true;
      return;
    }
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR);
    dialog->SetTitle(L"録画先を選択");
    P<IShellItem> item;
    PWSTR path = nullptr;
    if (FAILED(dialog->Show(win)) || FAILED(dialog->GetResult(&item)) ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
      return;
    next = path;
    CoTaskMemFree(path);
  }
  if (next.empty()) {
    notice = L"ビデオフォルダーが見つかりません";
    red = true;
    return;
  }
  permissionCheck = 0;
  folder = next;
  expectedDisk = 0;
  notice.clear();
  red = false;
  if (!set(L"movieFolder", folder) || !set(L"diskId", L"0")) {
    notice = L"保存先の設定を記憶できません";
    red = true;
  }
  refreshSpace(true);
}
void controlsState() {
  bool busy = rec.active;
  for (int i : {Codec, Quality, Duration, PickFolder, DefaultFolder, RangeChoice})
    EnableWindow(controls[i], !busy);
  EnableWindow(controls[Custom], !busy && sel(Duration) == 6);
  for (int i : {Plus15, Plus30, Unlimited})
    EnableWindow(controls[i], busy && rec.writing && !rec.stop && (i != Unlimited || rec.limit > 0));
  bool frame = false;
  {
    lock_guard lock(guardData);
    frame = bool(latest);
  }
  EnableWindow(controls[Record], busy ? !rec.stop : running && frame && issue.empty() && !closing);
  SetWindowText(controls[Record], busy ? (rec.stop ? L"確定中…" : L"録画停止") : L"録画開始");
}
void tick() {
  if (rec.active && rec.done) {
    rec.join();
    notice = rec.result;
    red = rec.failed || !rec.reason.empty();
    nextPoll = 0;
    layout();
    if ((red || !rec.reason.empty()) && hidden) {
      hidden = false;
      layout();
    }
  }
  refreshSpace();
  controlsState();
}
void toggleRecord() {
  if (rec.active) {
    rec.finish();
    controlsState();
    return;
  }
  refreshSpace(true);
  controlsState();
  if (!IsWindowEnabled(controls[Record]))
    return;
  auto p = plan();
  if (sel(Video) == 0 && !p.synthetic)
    return;
  if (!p.n || !p.d || p.seconds < 0)
    return;
  p.disk = expectedDisk;
  notice.clear();
  red = false;
  rec.launch(p);
  controlsState();
  layout();
}
void configure() {
  folder = test ? fs::current_path().wstring() : get(L"movieFolder", videosPath());
  expectedDisk = wcstoul(get(L"diskId").c_str(), nullptr, 10);
  for (auto s : {L"H.264", L"HEVC"})
    add(Codec, s);
  for (auto s : {L"高画質", L"標準", L"長時間"})
    add(Quality, s);
  for (auto s : {L"制限なし", L"15分", L"30分", L"60分", L"120分", L"180分", L"任意 (分)"})
    add(Duration, s);
  choose(Codec, clamp(_wtoi(get(L"codec").c_str()), 0, 1));
  choose(Quality, clamp(_wtoi(get(L"quality", L"1").c_str()), 0, 2));
  choose(Duration, clamp(_wtoi(get(L"duration").c_str()), 0, 6));
  SendMessage(controls[Custom], EM_SETLIMITTEXT, 5, 0);
  SetWindowText(controls[Custom], get(L"custom", L"45").c_str());
  init = true;
  tick();
}
void changed(int id) {
  if (!init)
    return;
  if (id == Quality || id == Duration || id == Codec) {
    set(L"quality", to_wstring(sel(Quality)));
    set(L"duration", to_wstring(sel(Duration)));
    set(L"codec", to_wstring(sel(Codec)));
  }
  if (id == Custom && minutes() > 0)
    set(L"custom", to_wstring(minutes()));
  nextPoll = 0;
  tick();
  if (id == Duration)
    layout();
}
void drawStatus(HDC dc, RECT r) {
  auto line = [&](int top, S text, COLORREF color) {
    RECT box{14, r.top + top, r.right - 12, r.top + top + 23};
    SetTextColor(dc, color);
    DrawText(dc, text.c_str(), -1, &box, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  };
  constexpr auto light = RGB(235, 235, 235), alert = RGB(255, 97, 98);
  line(265, L"保存先    " + folder, issue.empty() ? light : alert);
  line(288, issue.empty() ? storage : issue, issue.empty() ? RGB(160, 210, 234) : alert);
  S text = notice.empty() ? L"Ctrl+R  録画開始・停止    /    Ctrl+S  PNG保存" : notice;
  if (rec.active) {
    auto elapsed = rec.elapsed();
    double limit = rec.limit;
    text = rec.stop ? L"MP4を確定中…"
           : !rec.writing
               ? L"エンコーダーを準備中…"
               : L"● 録画中    " + clockText(elapsed) +
                     (limit ? L"    残り " + clockText(ceil(limit - elapsed)) : L"    制限なし") +
                     (rec.hardware ? L"    ハードウェア" : L"    MF") + L"    落ち " +
                     to_wstring(rec.drops.load()) + L" 枚";
  }
  line(311, text, red || rec.active ? alert : light);
}
} // namespace film
