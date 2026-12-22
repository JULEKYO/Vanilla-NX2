Vanilla — Windows helper do przechwytywania audio Cemu

Wersja testowa dla Windows 11 x86-64. Używa udokumentowanego mechanizmu Microsoft
WASAPI Application Loopback (ActivateAudioInterfaceAsync na wirtualnym urządzeniu
VAD\Process_Loopback). Wybiera WYŁĄCZNIE audio podanego procesu Cemu i jego dzieci
(ten zakres jest narzucony przez udokumentowaną opcję include-process-tree).
Nie przechwytuje systemowego/mikrofonowego audio, nie robi fallback na urządzenie
systemowe, niczego nie wysyła sam przez sieć, nie zakłada sterownika, nie zmienia
ustawień systemowych, nie wymaga admina. Dane wysyła wyłącznie na lokalne stdout.
Jeżeli proces Cemu ma kilka wyjść audio, mechanizm przechwytuje miks całego procesu;
jeżeli potrzebujesz wyłącznie GamePada, ustaw Cemu na jedno wyjście GamePad (bez TV).

Przykład samodzielny (CMD, nie starszy PowerShell, który może traktować stdout
jako tekst!):

  cemu-audio-loopback.exe 1234 --seconds 10 > capture.pcm

1234 = PID uruchomionego Cemu. Plik jest surowym S16LE stereo 48000 Hz, bez WAV.
Odsłuch za pomocą dowolnego playera raw PCM lub ffplay:

  ffplay -f s16le -ar 48000 -ac 2 capture.pcm

Dźwięk jest cichy, gdy Cemu nic nie odtwarza. Użyj tester RPX i A+B podczas
nagrywania. PID musi wskazywać Cemu.exe; gdy używasz innej nazwy exe, możesz
podać `--image <dokładna pełna ścieżka uzyskana z procesu>`. Nie używaj PID innej
aplikacji. PID i nazwa są sprawdzane przed aktywacją. Proces i uchwyt są śledzone,
a helper kończy po wyjściu Cemu, Control-C, zamknięciu rury stdout lub upływie
`--seconds 1..3600` (argument opcjonalny). Nie przechwytuje automatycznie po PID restart.

Dla bridge uruchamiaj przez subprocess.Popen z binarnym stdout=PIPE, buforowanie
0, stderr odrębne; czytaj na osobnym wątku. Strumień nie ma granic wiadomości!
Każda ramka audio zawiera dokładnie 4 bajty: L16LE, R16LE. Akumuluj 1024 bajty
(256 ramek stereo; 5,333 ms) przed skomponowaniem pakietu WSU AUDIO. W trybie
surowym helper sam emituje takie bloki; czytnik rury i tak może zwrócić częściowy blok.
Dla WSU1 v0.10 wysyłaj na istniejący socket media (port 4406) pakiety AUDIO=5:
  WSU1 | ver=1 | type=5 | seq BE u16 | timestampMs BE u32 | len BE u16 | PCM16 BE stereo
Długość payload 1024; każdą parę bajtów PCM16 zamień kolejnością. CONFIG media
ma 10 bajtów: width/u16, height/u16, fps/u8, videoCodec/u8, quality/u8,
audioCodec/u8=1, rate/u16=48000 (big endian). Wyślij tylko gdy faktycznie trzeba
włączyć audio/zmienić format, klient może zresetować dekoder przy zmianie CONFIG.
Brak systemowego fallback na inne audio.

Helper używa event-driven shared-mode WASAPI, PCM16 interleaved stereo,
48kHz, 192000 B/s. Kolejka jest ograniczona do 16 bloków (85,3 ms maksymalnego
backlog), normalnie powinna być prawie pusta; przy zwisie czytnika odrzuca najstarsze
pełne bloki zamiast wstrzymywać WASAPI. Rzeczywista latencja sterownika, Wi-Fi i
Switcha wymaga pomiaru na sprzęcie; 5,33 ms to wyłącznie czas bloku.
Zakończenie raportuje liczbę ramek/chunków, dropów kolejki i flag discontinuity do stderr.

Zbudowano jako PE32+ x86-64 Windows console przez Zig 0.17.1 (Clang + MinGW-w64),
bez dodatkowych DLL użytkownika: używa systemowych Kernel32, OLE32 i UCRT.
Build bez warningów -Werror. Zweryfikowany format binarny i importy; nie uruchomiono
na Windowsie, ponieważ środowisko build jest Linux. Nie obiecujemy działania audio
na konkretnym urządzeniu przed rzeczywistym testem. Brak aktywacji procesu/formatu
powoduje błąd, nie wybór całego systemu audio.

Źródła implementacji API:
https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/
https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-activateaudiointerfaceasync
https://learn.microsoft.com/en-us/windows/win32/api/audioclientactivationparams/ns-audioclientactivationparams-audioclient_activation_params
https://learn.microsoft.com/en-us/windows/win32/api/audioclientactivationparams/ns-audioclientactivationparams-audioclient_process_loopback_params

Rebuild w terminalu z Zig (Windows lub Linux):
  zig c++ -target x86_64-windows-gnu -O2 -std=c++17 -Wall -Wextra -Werror -municode -Wl,--subsystem,console -static cemu_audio_loopback.cpp -lole32 -luuid -o cemu-audio-loopback.exe
MSVC z aktualnym Windows SDK: `cl /EHsc /std:c++17 /O2 cemu_audio_loopback.cpp ole32.lib uuid.lib`.
