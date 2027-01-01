#pragma once
namespace film {
using movie::rec;
S folder, notice, storage, issue;
bool red = false, init = false;
S expected;
bool bindNext = false;
unsigned generation = 0;
std::future<movie::Space> pending;
unsigned pendingGeneration = 0;
movie::Space cached{L"保存先を確認中…"};
double nextPoll = 0, permissionCheck = 0;
void selectFolder(S path, bool bind) {
  folder = path;
  expected.clear();
  bindNext = bind;
  generation++;
  cached = {L"保存先を確認中…"};
  issue = cached.reason;
  nextPoll = permissionCheck = 0;
}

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
  p.destination = expected;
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
  if (!init)
    return;
  auto p = rec.active ? rec.plan : plan();
  bool completed = false;
  if (pending.valid() && pending.wait_for(chrono::seconds(0)) == std::future_status::ready) {
    auto answer = pending.get();
    if (pendingGeneration == generation) {
      cached = answer;
      completed = true;
    }
  }
  if (!completed && (force || now() >= nextPoll) && !pending.valid()) {
    nextPoll = now() + 2;
    bool verify = !rec.active && (force || now() >= permissionCheck || !cached.reason.empty());
    if (verify)
      permissionCheck = now() + 30;
    auto probe = [p, verify, bind = bindNext]() mutable {
      if (p.destination.empty()) {
        if (!bind)
          return movie::Space{L"旧設定または識別情報なし・保存先を選び直してください"};
        p.destination = movie::Directory(p.folder).identify().id;
      }
      return movie::inspect(p, verify);
    };
    if (test) {
      cached = probe();
      completed = true;
    } else {
      pendingGeneration = generation;
      pending = std::async(std::launch::async, probe);
    }
  }
  if (completed && bindNext && !cached.reason.empty())
    bindNext = false;
  if (bindNext && cached.reason.empty() && !cached.id.empty()) {
    expected = cached.id;
    bindNext = false;
    if (!set(L"movieFolder", folder) ||
        !set(L"destinationId", expected.find(L"session:") == 0 ? S() : expected)) {
      notice = L"保存先設定の記憶に失敗";
      red = true;
    }
  }
  auto s = cached;
  issue = s.reason;
  storage.clear();
  if (issue.empty() && (expected.empty() || expected != s.id))
    issue = L"保存先を再選択してください";
  if (issue.empty() && (!p.n || !p.d || !p.width || !p.height || ((p.width | p.height) & 1)))
    issue = L"録画には偶数の寸法と有効なfpsが必要です";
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
  selectFolder(next, true);
  notice.clear();
  red = false;
  if (!set(L"destinationId", L"") || !set(L"movieFolder", folder)) {
    notice = L"保存先設定の記憶に失敗";
    red = true;
  }
  refreshSpace(true);
  EnableWindow(controls[Record], FALSE);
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
    red = rec.outcome != movie::Recorder::Outcome::Normal;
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
  p.destination = expected;
  notice.clear();
  red = false;
  rec.launch(p);
  controlsState();
  layout();
}
void configure() {
  S saved = get(L"movieFolder");
  selectFolder(test            ? fs::current_path().wstring()
               : saved.empty() ? videosPath()
                               : saved,
               saved.empty() && get(L"diskId").empty());
  if (!saved.empty())
    expected = get(L"destinationId");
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
