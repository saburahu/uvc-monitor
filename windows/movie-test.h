// No device activation. Exercise synthetic generation, the live input queue and WM_CLOSE.
void movieTest() {
  FILE *log = _wfopen(L"movie-test.txt", L"w, ccs=UTF-8");
  expect(log != nullptr);
  auto &r = movie::rec;
  movie::Plan p;
  p.folder = fs::current_path().wstring();
  p.destination = movie::Directory(p.folder).identify().id;
  p.synthetic = bars();
  expect(p.rate() == 12000000);
  p.hevc = true;
  expect(p.rate() == 8000000);
  auto report = [&](int id) {
    r.join();
    fwprintf(log, L"case=%d video=%d audio=%d drop=%d hwAttribute=%d %ls\n", id, r.written.load(),
             r.sounds.load(), r.drops.load(), int(r.hardware.load()), r.result.c_str());
    fflush(log);
  };
  for (int testId : {0, 1, 2}) {
    p.hevc = testId == 1;
    p.seconds = testId == 2 ? 1 : 4;
    p.audio = p.tone = testId != 2;
    r.launch(p);
    while (!r.writing && !r.done)
      Sleep(5);
    if (r.writing) {
      r.extend(15);
      r.extend(30);
      expect(r.limit == p.seconds + 2700);
      r.extend(0);
      expect(!r.limit);
      r.extend(15);
      expect(r.limit >= 900);
      r.limit = p.seconds;
      png(p.synthetic, L"during.png");
    }
    while (!r.done)
      Sleep(10);
    report(testId);
    if (testId != 1)
      expect(!r.failed);
  }
  p.synthetic.reset();
  p.audio = true;
  p.seconds = 0;
  muted = true;
  auto darkFrame = make_shared<Frame>(1920, 1080), flash = make_shared<Frame>(1920, 1080);
  fill(flash->pixels.begin(), flash->pixels.end(), 0xffffff);
  r.launch(p);
  while (!r.writing && !r.done)
    Sleep(5);
  expect(r.writing);
  double start = r.epoch;
  double maxDraw = 0, totalDraw = 0;
  for (int i = 0; i < 180; i++) {
    double at = start + i / 60.;
    while (now() < at)
      Sleep(1);
    bool mark = i % 60 >= 30 && i % 60 < 36;
    latest = mark ? flash : darkFrame;
    r.video(latest, at, 100000000 + movie::ticks * i / 60);
    short pcm[1600]{};
    if (mark)
      for (int k = 0; k < 800; k++)
        pcm[2 * k] = pcm[2 * k + 1] = short(10000 * sin(6.283185307 * 600 * k / 48000));
    r.sound((BYTE *)pcm, 800, at);
    double before = now();
    draw(view);
    double renderTime = now() - before;
    maxDraw = max(maxDraw, renderTime);
    totalDraw += renderTime;
  }
  r.finish(L"映像入力停止");
  report(3);
  expect(!r.failed && r.sounds == 180);
  fwprintf(log, L"draws=180 maxDrawMs=%.3f avgDrawMs=%.3f\n", 1000 * maxDraw, 1000 * totalDraw / 180);
  p.synthetic = bars();
  p.audio = false;
  r.checkSpace = [](const movie::Plan &, bool) { return movie::Space{L"保存先切断"}; };
  r.launch(p);
  while (!r.done)
    Sleep(10);
  report(4);
  expect(r.failed && r.result.find(L"保存先切断") != S::npos);
  r.checkSpace = movie::inspect;
  latest.reset();
  toggle();
  S original = film::folder;
  auto gone = fs::current_path() / L"offline-test";
  expect(fs::create_directory(gone));
  film::selectFolder(gone.wstring(), true);
  film::refreshSpace(true);
  film::controlsState();
  expect(IsWindowEnabled(controls[Record]));
  auto saved = gone.wstring() + L"-saved";
  fs::rename(gone, saved);
  film::refreshSpace(true);
  film::controlsState();
  expect(!IsWindowEnabled(controls[Record]));
  expect(fs::create_directory(gone));
  film::refreshSpace(true);
  film::controlsState();
  expect(!IsWindowEnabled(controls[Record]));
  fs::rename(gone, gone.wstring() + L"-other");
  fs::rename(saved, gone);
  film::refreshSpace(true);
  film::controlsState();
  expect(IsWindowEnabled(controls[Record]));
  film::selectFolder(original, true);
  film::refreshSpace(true);
  choose(Duration, 6);
  SetWindowText(controls[Custom], L"10081");
  expect(film::minutes() == -1);
  SetWindowText(controls[Custom], L"10080");
  expect(film::minutes() == 10080);
  choose(Duration, 0);
  choose(Codec, 0);
  SendMessage(win, WM_COMMAND, Record, 0);
  while (!r.writing && !r.done)
    Sleep(5);
  expect(r.writing);
  Sleep(1100);
  fwprintf(log, L"case=5 WM_CLOSE %ls\n", fs::path(r.path).filename().c_str());
  fclose(log);
  SendMessage(win, WM_CLOSE, 0, 0);
}
