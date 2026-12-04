# Przypomnienia do montażu

Rzeczy łatwe do przeoczenia przy lutowaniu i składaniu sterownika. Odhaczaj po zrobieniu.

## Enkoder (KY-040)
- [ ] **Kondensatory 10 nF: z CLK do GND i z DT do GND, przylutowane bezpośrednio na module enkodera.**
      Te enkodery bywają „drżące” (drgania styków). Program to filtruje, ale kondensatory dają pewność.
- [ ] Podłączenie: CLK → D2, DT → D3, SW → D4, + → 5V, GND → GND.
- [ ] Gałka na oś 6 mm z wycięciem D. Jeśli kręcenie w prawo zmniejsza wartość: w firmware
      `ENC_REVERSE 1` albo zamienić przewody CLK i DT.

## Wyświetlacz OLED 1,3" SH1106
- [ ] **Kolejność pinów na tym module: VCC, GND, SCK, SDA** – sprawdzić opis na płytce przed lutowaniem
      (w innych modułach bywa GND, VCC).
- [ ] VCC → 5V, GND → GND, SCK → A5, SDA → A4.
- [ ] W firmware `OLED_SH1106 1`.
- [ ] 100 nF między VCC a GND przy module, krótkie przewody (do ~20 cm), z dala od silnika i 230 V.

## Arduino Nano
- [ ] Przy pierwszym wgrywaniu sprawdzić bootloader: działa „ATmega328P” = OK (Optiboot);
      działa tylko „Old Bootloader” = wgrać Optiboot (drugie Nano jako programator).
- [ ] Nano w podstawce (listwy żeńskie), dostęp do USB-C z zewnątrz obudowy.

## Klucz pompy i bezpieczeństwo
- [ ] **10 kΩ od wejścia TC4426 (D9) do GND** – obowiązkowe, trzyma pompę wyłączoną przy resecie.
- [ ] TC4426: VDD z punktu 12V_SAFE (źródło MOSFET-a) + 1 µF i 100 nF przy nóżce 6; IN B do GND.
- [ ] 10 Ω przed bramką IRF4905, dioda SR560 na wyjściu (katoda do + silnika).
- [ ] Przekaźnik bezpieczeństwa: przy module przekaźnika sprawdzić sterowanie stanem wysokim/niskim
      i ustawić `SAFETY_ACTIVE_HIGH` w firmware.

## Silnik pompy
- [ ] **Przed odcięciem wtyku zaznaczyć, który przewód był plusem** (minus = połączony z obudową).
      Zamiana biegunów odwraca obroty – pompa zębata zacznie ssać powietrze przez wylot.
- [ ] Trzeci przewód do krańcówki (31b) – albo w menu „Kontrola obrotu pompy” = nie.
- [ ] Na zaciskach silnika kondensator ceramiczny 100 nF / 50 V.
- [ ] Przewód przy silniku **lutowany na stałe** + koszulka termokurczliwa (najlepiej z klejem) i odciążenie
      opaską. Do wyjęcia pompy odkręca się przewód ze złącza śrubowego 3-pin w sterowniku – złącze opisać (+ / − / krańcówka).

## Krańcówka
- [ ] Przy sterowniku: 1 kΩ do +5 V, 4,7 kΩ w szereg do D8, 100 nF przy pinie do GND.

## Zasilanie (bez rezonansu i zakłóceń)
- [ ] Gałąź silnika i gałąź logiki osobno od zacisków zasilacza („gwiazda”).
- [ ] Bezpieczniki (gniazda KEYS3557-2): silnik **10 A** (AMF-10A), logika **3 A** (AMF-3A).

| Miejsce | Kondensatory |
|---|---|
| Tranzystor pompy (12 V) | **1000 µF / 35 V Panasonic FR (EEUFR1V102)** + 100 nF, tuż przy IRF4905 |
| Wejście przetwornicy (12 V) | **220 µF / 25 V (UFW1E221)** + 100 nF + **2,2 Ω** w szereg przed nimi |
| Wyjście przetwornicy (5 V) | **470 µF / 16 V (ECA1CM471)** + 100 nF |
| TC4426 (nóżka 6) | 1 µF + 100 nF, jak najbliżej układu |

- [ ] **470 µF / 16 V NIE na linię 12 V** – za mały zapas na szpilki przy wyłączaniu silnika.
- [ ] Sam ceramiczny na wejściu przetwornicy może rezonować z przewodem – elektrolit obowiązkowy.
- [ ] 100 Ω (CF1/4W-100R) między D9 a wejściem TC4426.

### Przetwornica HW-411 (LM2596S, regulowana)
- [ ] **Ustawić 5,0 V potencjometrem ZANIM podłączy się Arduino** (fabrycznie bywa ustawiona na pełne napięcie wejścia).
- [ ] Po ustawieniu zabezpieczyć śrubkę potencjometru kroplą lakieru lub kleju (drgania pieca).
- [ ] Wyjście 5 V → pin **5V** Nano (nie VIN), OLED, enkoder, moduł przekaźników.
- [ ] Opcjonalnie: dioda Zenera 5,6 V 1,3 W na wyjściu 5 V – przy awarii przetwornicy zwiera i przepala bezpiecznik logiki.
- [ ] Ferryt zatrzaskowy na przewodzie do pompy, przy sterowniku.

## Zasilanie z transformatora (części z białego sterownika)
- [ ] Transformator INDEL TSZZ 20/005M (12 V AC, 1,66 A) + mostek KBPC3510.
- [ ] Za mostkiem **4700 µF / 35 V** (bez niego napięcie pulsuje do zera – Arduino by się resetowało).
- [ ] Gałąź logiki przez **1N4007** do własnego kondensatora przed HW-411 (rozruch silnika nie ściąga logiki).
- [ ] **Zmierzyć napięcie DC bez obciążenia**: do 17,5 V OK; więcej → drugi HW-411 ustawiony na 13 V
      dla gałęzi silnika i TC4426 (TC4426 pracuje do 18 V).
- [ ] Bezpiecznik zwłoczny **T200 mA** po stronie 230 V transformatora, jeśli transformator go nie ma.
- [ ] Kostka EF 6751 (prawdopodobnie filtr przeciwzakłóceniowy) – sprawdzić miernikiem, wstawić na wejście 230 V.

## Przekaźnik YETI = Hollerton HH62P (cewka 220–240 V AC, 2 styki 10 A)
- [ ] Cewka: wyjście „Dmuchawa” YETI → cewka (piny cewki wg rysunku na boku obudowy,
      miernik: cewka ma kilka–kilkanaście kΩ).
- [ ] **Oba styki zwierne połączyć szeregowo** w linii +12 V do pompy – podwójna przerwa lepiej gasi łuk przy prądzie stałym.
- [ ] Gaśnik RC (100 nF X2 + 220 Ω) równolegle do cewki.
- [ ] Przewody lutowane do pinów zabezpieczyć koszulkami termokurczliwymi (albo podstawka 8-pin).

## Strona 230 V
- [ ] Gaśnik RC (100 nF X2 + 220 Ω) na cewce przekaźnika YETI.
- [ ] **STB niepotrzebny**: YETI ma sprzętowy termostat awaryjny 90 ±5 °C w szeregu z dmuchawą (instrukcja s. 8).
      Sprawdzić, czy jest **dobrze przymocowany opaską do rury wyjściowej z kotła i owinięty izolacją** (s. 5).
- [ ] Czujnik i termostat YETI nie mogą być zalane olejem (zakaz w instrukcji) – osłonić przy palniku.
- [ ] Instalacja CO musi być **otwarta** – YETI nie wolno stosować w systemie zamkniętym (instrukcja s. 4).
- [ ] W YETI: MIN obroty = MAX obroty = najwyższy bieg, CZAS PRZEDMUCHU = 0.
- [ ] Część 230 V oddzielona od 5 V (odstęp / przegroda), po lutowaniu płytka umyta i polakierowana.

## Moduł przekaźników 2-kanałowy (BITCHIP, z optoizolacją, sterowany stanem LOW)
- [ ] IN1 → A2 (przekaźnik bezpieczeństwa, 12 V do pompy), IN2 → pin dmuchawy palnika (230 V).
- [ ] VCC i JD-VCC (zworka założona) zasilane **prosto z przetwornicy 5 V**, nie przez pin 5V Nano.
- [ ] W firmware `SAFETY_ACTIVE_HIGH 0` (ustawione).
- [ ] Przewody 230 V tylko do zacisków kanału 2, z dala od pinów.
- [ ] Test: odłączony przewód IN = przekaźnik musi być wyłączony.

## Transoptor 230 V (sygnał z wyjścia „Dmuchawa” YETI → D5), zrobiony samemu
Części: PC817 (DIP-4) + podstawka, 2 × 100 kΩ 0,5 W, 1N4007, 100 nF ceramiczny, złącze śrubowe 2-pin 5,08 mm.
- [ ] L ─ 100 kΩ ─ 100 kΩ ─ nóżka 1 (anoda) PC817; N ─ nóżka 2 (katoda).
- [ ] 1N4007 równolegle do diody transoptora, **odwrotnie** (katoda do nóżki 1, anoda do nóżki 2).
- [ ] Nóżka 4 (kolektor) → D5, nóżka 3 (emiter) → GND, 100 nF między D5 a GND.
- [ ] Bez zewnętrznego rezystora podciągającego (podciąganie w programie).
- [ ] **≥ 6 mm odstępu** między stroną 230 V a 5 V, najlepiej szczelina w płytce pod transoptorem.
- [ ] Sprawdzić przed podłączeniem Arduino: przy 230 V na wejściu miernik między nóżkami 4 i 3 pokazuje przewodzenie.

## Obudowa (biała, po starym sterowniku pompy)
- [ ] Zostają w niej: transformator, mostek KBPC3510, przekaźnik HH62P, filtr EF 6751, przepusty kablowe.
- [ ] Strona 230 V (transformator, HH62P, filtr, transoptor) w jednej części, płytka z Nano w drugiej –
      przegroda albo ≥ 6 mm odstępu; przewody 230 V przypięte opaskami, żeby po urwaniu nie dotknęły 5 V.
- [ ] Pokrywa: okno na OLED (zakleić od środka pleksi / przezroczystą folią), otwór na oś enkodera, otwór na buzzer.
- [ ] Montaż w miejscu ≤ 45 °C – nie nad drzwiczkami pieca (jak YETI).
- [ ] Nano z dostępem do USB (do wgrywania) bez wyjmowania płytki.

## Diody stanu (diody 5 V z wbudowanym rezystorem)
- [ ] Zielona „Praca” → D11, żółta „Pompa” → A1, czerwona „Awaria” → A3; katody (krótsza nóżka) do GND.
- [ ] Zielona ma ZAWSZE migać – stała = zawieszony program.
- [ ] (opcja) „12 V pompy”: dioda 5 V + 1,5 kΩ w szereg z +12V_SW (za HH62P) do GND – świeci, gdy YETI zamknął przekaźnik.
