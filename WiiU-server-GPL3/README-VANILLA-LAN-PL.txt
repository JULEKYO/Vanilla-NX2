Vanilla Switch 2 — tryb Wii U LAN (BEZ PC) — eksperymentalny

To nie jest natywne parowanie bezprzewodowego GamePada. Wii U z Aroma wysyła
obraz własnym połączeniem LAN do aplikacji Vanilla na Switchu 2. Żaden komputer
nie musi pracować między konsolami. Połączenie wykorzystuje normalne lokalne Wi-Fi
lub Ethernet Wii U, nie specjalny moduł radiowy GamePada. Internet nie jest
wymagany podczas gry; router/punkt dostępowy musi umożliwiać komunikację lokalną.

1. Wii U musi mieć uruchomione środowisko Aroma. Wypakuj folder „wiiu” na kartę SD.
   Pliki wiiu/environments/aroma/plugins/wsu-input.wps i wsu-stream.wps
   mają być obok pozostałych pluginów. Nie instaluj zdublowanych plików WSU.
2. Połącz Wii U i Switch 2 z tą samą zaufaną siecią lokalną. Nie przekierowuj
   żadnych portów na routerze, nie używaj publicznego Wi-Fi ani sieci gościnnej.
3. Na Switchu 2 uruchom Vanilla (kaiHEN) i odczytaj jego IPv4 (adres widoczny też
   w Ustawieniach konsoli > Internet). Na Wii U uruchom Aroma i grę, w której
   GamePad jest aktywny. Otwórz menu pluginów kombinacją L + D-Pad Down + SELECT
   (Minus). Jeśli menu wyświetla „Wii U IPv4: not connected”, sprawdź Wi-Fi Wii U.
4. W „Vanilla LAN stream” przepisz adres IPv4 Switcha 2 do „Trusted Switch 2 IPv4
   address” i włącz „Enable trusted LAN streaming”. Zanotuj adres „Wii U IPv4”.
   Domyślnie źródłem obrazu jest GamePad. Zmiana „GamePad screen” na Off wybiera
   ekran TV w następnym uruchomieniu tytułu. Dźwięk jest opcjonalny (eksperymentalny,
   domyślnie wyłączony). Najpierw testuj z 428x240, 20 FPS, JPEG quality 60.
5. W „Vanilla LAN input” wpisz ten sam adres IPv4 Switcha 2, włącz „Enable trusted
   LAN controllers”. Pozostaw włączony „Player 1 (GamePad)”.
6. Na Switchu wybierz tryb Wii U LAN, wprowadź IPv4 Wii U. Oba pluginy używają
   UDP (4404 — sterowanie, 4406 — obraz/dźwięk). Nie ma żadnego pośrednika PC.
7. Po grze wyłącz oba przełączniki „Enable trusted LAN...”. Po zmianie adresu IPv4
   Switcha 2 zaktualizuj go w obu pluginach. Aby usunąć pluginy, usuń ich dwa pliki
   z folderu Aroma podczas gdy Wii U jest wyłączona.

UWAGA: to build testowy. Natywne pluginy skompilowano i zweryfikowano format
PowerPC/Cafe OS, a upstreamowy protokół ma 178 zaliczonych testów na komputerze,
ale nie testowano jeszcze uruchomienia na prawdziwym Wii U. Mogą wystąpić błędy,
spowolnienie gry, brak obrazu w tytułach bez DRC scanout, brak dźwięku lub problemy
z dotykiem. Nie potwierdzono pracy bez fizycznego GamePada; może być potrzebny
do konfiguracji Aroma i uruchomienia DRC w grze. Tryb nie zastępuje sprzętowego
parowania Wii U; nie działa na konsoli bez Aroma. Nie modyfikuje firmware/NAND.
Jeżeli gra się zawiesza, wyłącz oba pluginy lub usuń ich pliki z SD. Jeżeli
stream obciąża grę, zmniejsz rozdzielczość, FPS i jakość, wyłącz audio. Raw UDP nie
jest szyfrowane: oba pluginy wymagają ręcznego opt-in oraz zgodnego prywatnego IPv4
Switcha; korzystaj wyłącznie z własnej zaufanej sieci. Nie wystawiaj portów do Internetu.

Autorstwo: Wii-Sec-U contributors (GPL-3.0-or-later), podstawa źródłowa commit
 d56b288 z https://github.com/DoperDodge/Wii-Sec-U. Zmiany Vanilla LAN: GamePad/TV,
 kontrole adresu i źródła, opt-in, synchronizacja GPU i AA resolve, konfiguracja
 adresu konsoli. Pełny kod źródłowy pluginów i dokumentacja build w odrębnym ZIP
 Vanilla-WiiU-LAN-AudioFix-source.zip (GPL-3.0-or-later), zbudowany z devkitPPC/WUT/WUPS.

Aktualizacja: zgodność z Switch 2 Vanilla v0.18 sprawdzono na komputerze
(z oryginalnym symulatorem Wii-Sec-U: dwie sesje, obraz RAW, sterowanie,
neutralizacja przy rozłączeniu i ponowne połączenie; osobny test pakietów
MJPEG/PCM16 i dotyku). Poprawiono konkretny błąd dźwięku: częściowo zapełniona
kolejka AX nie traci próbek przed zebraniem pełnego pakietu 256 stereo klatek;
przy braku połączenia nie zbiera starego dźwięku. Audio dalej domyślnie OFF i
wymaga testu konsolowego. Gyro Switcha nie jest jeszcze przekazywany do Wii U
(gyro działa w odrębnym trybie Cemu). Nie wymaga parowania czterema symbolami;
wybierz Wii U LAN, Setup, wpisz IPv4, Back, Connect. Zostaw oryginalny GamePad
podłączony podczas pierwszych testów. Wymaga Aroma; nie instaluj na Wii U bez
Aroma i nie włączaj żadnego przekierowania portów.
