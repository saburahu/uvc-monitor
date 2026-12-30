#define wWinMain monitorMain
#include "main.cpp"
#undef wWinMain
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
  if (argc < 2)
    return 2;
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  check(MFStartup(MF_VERSION));
  try {
    devices();
    vector<Device> found;
    for (auto &v : videos)
      if (v.name == argv[1])
        found.push_back(v);
    if (found.size() != 1 || found[0].id == L"bars")
      return 3;
    auto v = found[0];
    auto list = enumerate(v.id);
    wprintf(L"modes=%zu\n", list.size());
    S audio = L"off";
    int matches = 0;
    for (auto &d : audios)
      if (d.box != GUID_NULL && d.box == v.box) {
        matches++;
        if (d.name.find(v.name) != S::npos)
          audio = d.id;
      }
    wprintf(L"containerMatches=%d audio=%d\n", matches, int(audio != L"off"));
    if (argc < 3) {
      for (int i = 0; i < int(list.size()); i++)
        wprintf(L"%d %ls\n", i + 1, list[i].label().c_str());
      return 0;
    }
    int first = _wtoi(argv[2]), end = argc > 3 ? _wtoi(argv[3]) : first;
    if (!end)
      end = int(list.size());
    if (first < 1 || first > end || end > int(list.size()))
      return 4;
    muted = true;
    if (argc < 5 || S(argv[4]) != L"--muted" || matches != 1)
      audio = L"off";
    FILE *file = _wfopen(L"measurements.tsv", L"a, ccs=UTF-8");
    if (!file)
      return 5;
    for (int i = first - 1; i < end; ++i) {
      actual = received = audioMsg = warning = measurement = L"";
      latest.reset();
      finished = false;
      quitCapture = false;
      rendered = 0;
      worker = thread(run, v.id, i, list[i], audio);
      double start = now();
      while (!finished && now() - start < 19) {
        Sleep(50);
        lock_guard lock(guardData);
        if ((measurement.find(L"初回") == 0 || measurement.find(L"再測定  ") == 0) &&
            measurement.find(L"再測定中") == S::npos)
          break;
      }
      quitCapture = true;
      worker.join();
      if (audio != L"off")
        audioMsg += L" mutedFrames=" + to_wstring(rendered.load());
      fwprintf(file, L"%d\t%ls\t%ls\t%ls\t%ls\t%ls\t%ls\n", i + 1, list[i].label().c_str(),
               actual.c_str(), received.c_str(), measurement.c_str(), warning.c_str(), audioMsg.c_str());
      fflush(file);
      wprintf(L"%d %.2fs\n", i + 1, now() - start);
      fflush(stdout);
      if (!latest)
        break;
    }
    fclose(file);
  } catch (HRESULT hr) {
    printf("error %08x\n", unsigned(hr));
    return 6;
  }
  MFShutdown();
  CoUninitialize();
  return 0;
}
