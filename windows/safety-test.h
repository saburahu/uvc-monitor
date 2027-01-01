#pragma once
// These entry points run only with the synthetic device list in a private test directory.
void safetyTest(bool minute, bool restore) {
  using namespace movie;
  using Fault = Recorder::Fault;
  using Outcome = Recorder::Outcome;
  Plan p;
  p.folder = fs::current_path().wstring();
  p.destination = Directory(p.folder).identify().id;
  expect(!p.destination.empty());
  if (restore) {
    expect(!film::bindNext && film::expected == p.destination && film::issue.empty());
    return;
  }
  FILE *log = _wfopen(minute ? L"minute.txt" : L"safety.txt", L"w, ccs=UTF-8");
  expect(log);
  auto begin = [&] {
    rec.launch(p);
    while (!rec.done && !rec.writing)
      Sleep(2);
  };
  auto report = [&](const wchar_t *id) {
    while (!rec.done)
      Sleep(5);
    rec.join();
    fwprintf(log, L"%ls\t%d\t%d\t%d\t%d\t%d\t%d\t%ls\n", id, rec.written.load(), rec.sounds.load(),
             rec.drops.load(), rec.hardware.load() ? 1 : 0, rec.clipped.load(), rec.rejected.load(),
             rec.result.c_str());
    fflush(log);
  };
  auto scene = bars();
  if (minute) {
    choose(Duration, 6);
    SetWindowText(controls[Custom], L"1");
    choose(Codec, 0);
    toggle();
    film::refreshSpace(true);
    SendMessage(win, WM_COMMAND, Record, 0);
    expect(rec.active);
    report(L"minute");
    expect(rec.timed && running && rec.written > 0);
    fclose(log);
    return;
  }
  auto different = p;
  different.destination = L"another-volume/" + p.destination;
  expect(!inspect(different, false).reason.empty());
  different.destination.clear();
  expect(!inspect(different, false).reason.empty());
  film::selectFolder(p.folder, false);
  film::refreshSpace(true);
  expect(!film::issue.empty());
  film::selectFolder(p.folder, true);
  film::refreshSpace(true);
  expect(film::issue.empty());
  // Replacing the directory between UI validation and opening the file must not create a movie.
  auto path = fs::current_path() / L"selected";
  expect(fs::create_directory(path));
  Plan swap = p;
  swap.folder = path.wstring();
  swap.destination = Directory(swap.folder).identify().id;
  expect(inspect(swap, false).reason.empty());
  fs::rename(path, L"original");
  expect(fs::create_directory(path));
  rec.launch(swap);
  report(L"swap");
  expect(rec.failed && fs::is_empty(path));
  fs::rename(path, L"replacement");
  fs::rename(L"original", path);
  expect(inspect(swap, false).reason.empty());
  // Feed beyond the cutoff. Mock a delayed first image and send 1024-frame packets across it.
  for (int pass = 0; pass < 3; pass++) {
    p.hevc = pass == 1;
    p.audio = true;
    p.seconds = 1;
    p.n = pass == 2 ? 60000 : 60;
    p.d = pass == 2 ? 1001 : 1;
    begin();
    if (!rec.writing) {
      report(L"unavailable");
      expect(p.hevc);
      continue;
    }
    rec.extend(0);
    rec.extend(15);
    rec.extend(30);
    expect(rec.limit >= 2700);
    rec.limit = 3;
    Sleep(140);
    expect(rec.elapsed() == 0);
    double first = now();
    int audio = 0;
    short pcm[2048]{};
    for (int i = 0; i < 185; i++) {
      auto pts = ticks * i * p.d / p.n;
      while (now() < first + pts / double(ticks))
        Sleep(1);
      rec.video(scene, first + pts / double(ticks), pts + 10 * ticks);
      while (audio * 1LL * p.n < (i + 1) * 48000LL * p.d) {
        for (int k = 0; k < 1024; k++) {
          int j = (audio + k) % 48000;
          pcm[2 * k] = pcm[2 * k + 1] = short(5000 * sin(6.283185307 * 440 * j / 48000));
        }
        rec.sound((const BYTE *)pcm, 1024, first + audio / 48000.);
        audio += 1024;
      }
    }
    report(pass == 0 ? L"avc" : pass == 1 ? L"hevc" : L"ntsc");
    expect(rec.timed && rec.written == 180 && rec.clipped > 0 && rec.rejected > 0 && !rec.failed);
  }
  p = Plan{};
  p.folder = fs::current_path().wstring();
  p.destination = Directory(p.folder).identify().id;
  p.audio = true;
  for (int k = 0; k < 3; k++) {
    begin();
    expect(rec.writing);
    auto t = now();
    short pcm[1600]{};
    for (int i = 0; i < 240 && !rec.stop; i++) {
      while (now() < t + i / 60.)
        Sleep(1);
      rec.video(scene, t + i / 60., i * ticks / 60);
      if (k == 2 && (i == 0 || i == 120))
        for (int j = 0; j < 800; j++)
          pcm[2 * j] = pcm[2 * j + 1] = short(6000 * sin(6.283185307 * (i ? 900 : 480) * j / 48000));
      if ((k && i < 30) || (k == 2 && i >= 120))
        rec.sound((BYTE *)pcm, 800, t + i / 60.);
    }
    if (k == 2) {
      rec.finish();
      report(L"resume");
      expect(rec.written == 240 && rec.sounds == 150 && !rec.drops && !rec.failed);
      continue;
    }
    report(k ? L"audioStop" : L"noAudio");
    expect(!rec.drops && rec.reason == L"音声入力停止" && rec.result.find(L"保存完了") == S::npos);
    if (!k)
      expect(rec.result.find(L"音声なし") != S::npos);
  }
  p.audio = false;
  begin();
  expect(rec.writing);
  double start = now();
  for (int i = 0; i < 30; i++) {
    rec.video(scene, start + i / 60., i == 15 ? 0 : i * ticks / 60);
    Sleep(17);
  }
  rec.video(make_shared<Frame>(640, 480), now(), ticks);
  report(L"size");
  expect(rec.outcome == Outcome::Partial && rec.written == 30);
  begin();
  expect(rec.writing);
  start = now();
  for (int i = 0; i < 300; i++)
    rec.video(scene, start + i / 60., i * ticks / 60);
  rec.finish(L"映像入力停止");
  report(L"overload");
  expect(rec.drops > 0);
  p.synthetic = scene;
  rec.checkSpace = [](const Plan &, bool) { return Space{L"空き容量不足"}; };
  begin();
  report(L"capacity");
  expect(rec.failed && rec.reason == L"空き容量不足");
  rec.checkSpace = inspect;
  for (auto fault : {Fault::Write, Fault::Finalize, Fault::Encoder}) {
    rec.fault = fault;
    begin();
    if (fault == Fault::Finalize) {
      Sleep(500);
      rec.finish(L"映像入力停止");
    }
    report(fault == Fault::Write ? L"write" : fault == Fault::Finalize ? L"final" : L"encoder");
    expect(rec.outcome != Outcome::Normal);
    if (fault == Fault::Finalize)
      expect(rec.result.find(L"映像入力停止") != S::npos && rec.result.find(L"MP4確定失敗") != S::npos);
  }
  rec.fault = Fault::None;
  p.seconds = .6;
  begin();
  Sleep(450);
  rec.extend(15);
  Sleep(300);
  expect(!rec.stop);
  rec.extend(0);
  expect(!rec.limit);
  rec.finish();
  report(L"extend");
  expect(!rec.timed && !rec.failed);
  fclose(log);
}
