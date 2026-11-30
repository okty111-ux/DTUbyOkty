# DTUbyOkty

Lekkie DTU dla **jednego falownika Hoymiles** (HMS, HMT, MIT – radio CMT2300A) na zwykłym **ESP32 (4 MB)** z modułem radiowym **Ebyte E49** (E49-900M20S).

Komunikacja z falownikiem to biblioteka radiowa z [OpenDTU](https://github.com/tbnobody/OpenDTU) z poprawkami z [OpenDTU-Fusion-SolarEdge](https://github.com/okty111-ux/OpenDTU-Fusion-SolarEdge). Reszta jest napisana od nowa i jest dużo mniejsza: bez MQTT, wyświetlaczy, Ethernetu i licznika energii.

## Co potrafi

- **Pulpit:** moc teraz, energia dziś i łącznie, limit mocy, wykres dnia co 5 minut, wejścia DC (panele), sieć AC, temperatura i sprawność.
- **Historia:** dni (do 400) i miesiące (do 20 lat), zapisane w pamięci ESP32. Historia nie znika po aktualizacji.
- **Sterowanie:**
  - limit mocy w % lub W (chwilowy albo trwały);
  - włączanie i wyłączanie produkcji;
  - restart falownika.
- **Noc:** po zachodzie słońca DTU nie odpytuje falownika. Dzięki temu w nocy nie ma błędów „brak odpowiedzi” ani starych wartości. Wymaga podania położenia w Ustawieniach.
- **Aktualizacja z GitHuba:** jednym przyciskiem. Plik jest sprawdzany sumą SHA-256 przed instalacją. Można też wgrać plik `.bin` z komputera.
- **PVOutput.org:** opcjonalne wysyłanie mocy, energii dnia, temperatury i napięcia co 5, 10 lub 15 minut na darmowy portal [pvoutput.org](https://pvoutput.org). Wykresy są dostępne z każdego miejsca. W Ustawieniach podajesz klucz API i numer instalacji (System Id).
- **Wi-Fi:** gdy nie ma ustawionej sieci albo sieć domowa nie działa przez minutę, DTU włącza własny punkt dostępu:
  - nazwa: **DTUbyOkty-XXXXXX**;
  - hasło: `dtubyokty`;
  - strona: http://192.168.4.1.

Strona jest pod adresem **http://dtubyokty.local** albo pod adresem IP z routera. Zmiany ustawień wymagają hasła administratora:

- użytkownik: `admin`;
- hasło na start: `admin`. **Zmień je w Ustawieniach.**

## Podłączenie E49 do ESP32

| E49 (CMT2300A) | ESP32 |
|---|---|
| VCC | **3V3** (nie 5 V!) |
| GND | GND |
| SDIO | GPIO 23 |
| SCLK | GPIO 18 |
| CSB | GPIO 19 |
| FCSB | GPIO 21 |
| GPIO3 | GPIO 22 |
| GPIO1, GPIO2 | nie podłączać |

Pod VCC/GND modułu warto dać kondensator 100 µF. Antena musi być podłączona przed włączeniem zasilania.

Jeśli płytka ma moduł połączony z innymi pinami, numery pinów można zmienić w **Ustawienia → Moduł radiowy**.

## Pierwsze wgranie (USB)

1. Pobierz `dtubyokty.factory.bin` z najnowszego [wydania](../../releases/latest).
2. Wgraj plik pod adres **0x0**, np. przez https://espressif.github.io/esptool-js/ (Chrome/Edge, przycisk Connect, adres 0x0, Program). Możesz też użyć polecenia:
   `esptool.py --chip esp32 write_flash 0x0 dtubyokty.factory.bin`
3. Połącz się z siecią **DTUbyOkty-XXXXXX** (hasło `dtubyokty`) i otwórz http://192.168.4.1.
4. W **Ustawieniach** podaj:
   - sieć Wi-Fi;
   - numer seryjny falownika z naklejki;
   - położenie (szerokość i długość geograficzną).

   Potem kliknij **Zapisz**.

Kolejne wersje instalujesz z zakładki **Aktualizacja**.

## Budowanie

Workflow **Wydanie DTUbyOkty** (Actions → Run workflow, numer wersji) wykonuje te kroki:

1. Pobiera OpenDTU z łatkami Fusion.
2. Kopiuje bibliotekę radiową (`scripts/fetch_libs.sh`).
3. Buduje program przez PlatformIO.
4. Publikuje wydanie `vN` z plikami `dtubyokty.bin`, `dtubyokty.factory.bin` i `SHA256SUMS.txt`.

## Licencja

GPL-2.0-or-later, jak OpenDTU.
