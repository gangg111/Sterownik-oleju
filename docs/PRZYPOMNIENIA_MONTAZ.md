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
- [ ] Złącze 3-pinowe przy pompie i przy sterowniku (pompa będzie wyjmowana do czyszczenia).

## Krańcówka
- [ ] Przy sterowniku: 1 kΩ do +5 V, 4,7 kΩ w szereg do D8, 100 nF przy pinie do GND.

## Zasilanie (bez rezonansu i zakłóceń)
- [ ] Gałąź silnika i gałąź logiki osobno od zacisków zasilacza („gwiazda”).
- [ ] Na wejściu przetwornicy 12→5 V **elektrolit 100–220 µF** obok 100 nF (sam ceramiczny może rezonować z przewodem).
- [ ] 1000 µF / 25 V tuż przy tranzystorze pompy.
- [ ] Ferryt zatrzaskowy na przewodzie do pompy, przy sterowniku.

## Strona 230 V
- [ ] Gaśnik RC (100 nF X2 + 220 Ω) na cewce przekaźnika YETI.
- [ ] STB (bimetal 95 °C z ręcznym resetem) w szereg z cewką przekaźnika YETI.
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
