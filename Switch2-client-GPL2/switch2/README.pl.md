VANILLA SWITCH 2 — CHRISTMAS TEST / 0.4 — CEMU

TO JEST WERSJA TESTOWA. Nie uruchamialiśmy jej na fizycznym Wii U ani Switchu 2.
Tryb Wii U over LAN nie wymaga komputera podczas gry, lecz wymaga Aroma
na Wii U oraz dwóch pluginów .wps. To streaming i wirtualny kontroler w grze,
nie fabryczne sparowanie GamePada z konsolą.

1. Switch 2: skopiuj zawartość folderu Switch2-SD do katalogu głównego SD.
   Uruchom Vanilla-Switch2.nro w swoim działającym homebrew (kaiHEN, hbmenu).
   W menu wybierz Wii U over LAN. Zapisz adres Switch IP widoczny u góry.

2. Wii U: jeżeli jeszcze nie masz Aroma, użyj aktualnego poradnika jego twórców:
   https://wiiu.hacks.guide/ (część Aroma), https://aroma.foryour.cafe/
   Po instalacji Aroma skopiuj zawartość WiiU-SD do katalogu głównego SD.
   Uruchom Aroma ponownie; użyj zwykłego kontrolera/GamePada do konfiguracji.
   Oba pluginy są WYŁĄCZONE domyślnie. W grze otwórz menu pluginów Aroma
   (L + D-pad dół + SELECT/Minus na GamePadzie). W wsu-input:
   - Trusted Switch 2 IPv4 address: wpisz adres Switcha z punktu 1;
   - Enable trusted LAN controllers: ON; Player 1 (GamePad): ON.
   W wsu-stream:
   - Trusted Switch 2 IPv4 address: ten sam adres Switcha;
   - Enable trusted LAN streaming: ON;
   - GamePad screen: ON (TV mode to OFF; zmiana od następnego uruchomienia gry);
   - na początek 428x240, 20 FPS, JPEG quality 60;
   - Stream audio: OFF na pierwszy test, opcjonalnie ON po sprawdzeniu obrazu.

3. Obie konsole muszą być w tej samej zaufanej sieci domowej (bez izolacji
   urządzeń). Możesz mieć Switcha po Wi-Fi 5 GHz, a Wii U po Wi-Fi lub Ethernet.
   Odczytaj Wii U IPv4 z menu któregokolwiek pluginu Aroma.
   Na Switchu wybierz X / Set address i wpisz IP Wii U, a potem Connect.
   Nie jest potrzebny numer parowania z ikonami ani Linux/Pipe.
   Po pokazaniu obrazu HOME ma być przekazywany do Wii U, a C wracać do menu
   Vanilla (eksperymentalne przechwytywanie zdarzeń hid:sys na Switchu 2).
   Działa tylko w trakcie transmisji, nie blokuje systemu na stałe.
   Jeśli system nie udostępnia zdarzeń: L3+R3 = Wii U HOME, L+R+Minus =
   rozłączenie i powrót do Vanilla. Długie HOME pozostaje ścieżką awaryjną.
   Gdy nie ma jeszcze obrazu, B anuluje oczekiwanie.
   Po rozłączeniu i wyjściu zwalniane są uchwyty zdarzeń i blokada HOME.
   Nie przekierowuj portów ani nie wystawiaj pluginów do Internetu.
   Jeśli IP Switcha zmieni się, popraw Trusted IPv4 w obu pluginach.

MUZYKA MENU
Oryginalny plik Mii Maker - Main Menu (przesłany przez Ciebie), cały utwór
w stereo 48 kHz, Opus ok. 144 kb/s. Wbudowany w NRO, odtwarzany w pętli na
menu i ekranie symboli. Po rozpoczęciu połączenia muzyka menu jest
zatrzymywana; dźwięk gry używa osobnego cyklu buforów.
Do aktualizacji 0.2/0.3 wystarczy podmienić Vanilla-Switch2.nro; pluginy Wii U i
konfiguracja adresów pozostają takie same.

4. Pierwszy test: uruchom grę w trybie offline, sprawdź obraz, A/B, gałki i dotyk.
   W razie opóźnień ustaw 214x120 lub 10–15 FPS. W razie problemu wyłącz
   pluginy w Aroma, usuń ich dwa pliki z SD lub uruchom Aroma w trybie
   bez pluginów (zgodnie z dokumentacją Aroma).

NATYWNE 5 GHz / DIRECT GAMEPAD
Ta opcja jest diagnostyczna. Pokazuje stan sieci i pozwala wykonać
opcjonalny skan Wi-Fi (nie paruje, nie zmienia profilu i nie zapisuje pamięci
systemowej). Nie oznacza, że Switch 2 potrafi już zastąpić fabryczny GamePad:
Wii U używa niestandardowej odmiany WPS/WPA2, której dostępne publiczne API
libounce nie obsługuje. Wersja nie modyfikuje firmware'u radia ani NAND.
Skan wykorzystuje eksperymentalną wersję ABI, dlatego może zwrócić błąd lub
nie zauważyć Wii U. Nie uruchamiaj go podczas połączenia/gry.
Tryb Vanilla Pipe zachowany dla poprzedniego wariantu z Linuksem.

OGRANICZENIA
Wii U koduje obraz w oprogramowaniu (MJPEG); to może spowolnić grę.
Streaming GamePada/TV, wejścia i dźwięk są ścieżkami testowymi, nie osiągnięto
jeszcze potwierdzonego bezpośrednio na sprzęcie 60 FPS. Dźwięk eksperymentalny,
bez mikrofonu, żyroskopu, wibracji i gwarancji działania w każdej grze/menu.
Wii U może nadal wymagać normalnego GamePada do pierwszej konfiguracji.

WERYFIKACJA
- Natywne ARM64 NRO libounce, natywne PowerPC WUPS .wps: kompilacja OK.
- Protokoły: testy na PC z prawdziwymi lokalnymi gniazdami UDP, symulator Wii U
  oraz niezależny pakiet testowy MJPEG/PCM i pełny stan kontrolera.
- Menu i dotyk: podglądy wyrenderowane z kodu UI na PC.
- Odtwarzacz Opus: pełny utwór + zapętlenie, test prawdziwym dekoderem na PC.
- HOME/C: test w symulacji usług i wątków, nie na sprzęcie.
  Podstawa ABI zdarzenia C: współczesna implementacja Switch 2 Moonlight/Borealis
  https://github.com/XITRIX/borealis (komenda 171 usługi hid:sys).
- Brak dostępu do realnych konsol: pierwsze połączenie wymaga Twojego testu.

ŹRÓDŁA / LICENCJE
Vanilla: https://github.com/vanilla-wiiu/vanilla (GPL-2.0-only)
Wii-Sec-U (odrębne pluginy, GPL-3.0-or-later): https://github.com/DoperDodge/Wii-Sec-U
SDK Switch2: https://github.com/ouncebrew/ounce-devkit
Natywne połączenie GamePad: https://github.com/vanilla-wiiu/vanilla/wiki/Connecting
Dodatkowa sprzętowa alternatywa bez PC, niepotwierdzona na Switchu 2:
https://github.com/vanilla-wiiu/vanilla/tree/master/pipe/rtl8720df

NOWY TRYB CEMU (PC jako TV, Switch jako GamePad)
Pobierz osobno Vanilla-Cemu-Bridge-Windows.zip. Rozpakuj na PC i uruchom
INSTALL-CEMU-PROFILE.cmd, następnie START-CEMU-BRIDGE.cmd. Bridge nie
instaluje sterownika; używa DSU na 127.0.0.1:26760 oraz przechwytywania
osobnego okna Cemu. W Cemu wybierz profil Vanilla-Switch2 i włącz
Options -> Separate GamePad view. Nie minimalizuj widoku GamePada.
W Vanilla 0.4 wybierz Cemu, wpisz IP PC i Connect. Adres Cemu zapisuje się
osobno od Wii U i Pipe. HOME/C i poprzednie tryby pozostają.
W trybie Cemu dźwięk gry pozostaje na PC, obraz JPEG do 30 FPS, przyciski,
gałki i dotyk DSU. Nie potwierdzono jeszcze działania na fizycznym Switchu
ani przechwytywania okna Windows. Prawdziwy test lokalny UDP z klientem NRO
na PC oraz pakietami DSU i pełnymi klatkami JPEG przeszedł.
