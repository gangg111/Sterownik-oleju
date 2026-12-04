# Lista zakupów TME

Odtworzona z koszyka. Pozycja „?” = symbol nieznany, trzeba wyszukać ponownie.

| Symbol TME | Ilość | Co to | Do czego |
|---|---|---|---|
| TC4426AEOA | 2 | sterownik bramek, SO8 | klucz pompy (1 + zapas) |
| IRF4905PBF | 2 | P-MOSFET TO-220 | klucz pompy (1 + zapas) |
| SK29-25S | 2 | radiator TO-220 | pod IRF4905 |
| TO220-SET | 2+ | zestaw izolacyjny TO-220 (podkładka + tulejka) | izolacja IRF4905 i MBR1045 od radiatora |
| MBR1045-SIR | 2 | dioda Schottky 10 A | gasząca na silniku |
| 1N4007-DC | 5 | dioda 1 A | transoptor, gałąź logiki |
| BZX85C5V6-TAP | 5 | dioda Zenera 5,6 V 1,3 W | zabezpieczenie szyny 5 V przy awarii przetwornicy |
| PC817X1NSZ1B | 2 | transoptor DIP-4 | sygnał 230 V z YETI → D5 |
| K104K10X7RF5UL2 | 12 | 100 nF / 50 V | odsprzęganie, filtry |
| RDER71H105K2K1H03B | 4 | 1 µF / 50 V | zasilanie TC4426 |
| UFW1E221MPD1TD | 5 | 220 µF / 25 V | wejście przetwornicy |
| RD1V478M1835MBB | 1 | 4700 µF / 35 V, 105 °C | za mostkiem prostowniczym |
| MKP-X2-100NR10/310 | 10 | 100 nF X2 310 V AC | gaśnik RC na cewce HH62P |
| ? (szukaj „220R 1W”) | 1+ | rezystor 220 Ω 1 W | gaśnik RC |
| SIOV-S10K275 | 2 | warystor 275 V AC | wejście transformatora + cewka HH62P |
| MF006FF1003A50 | 100 | 100 kΩ 0,6 W | transoptor 230 V |
| YR1B10KCC | 5 | 10 kΩ | dzielniki, wejście TC4426 do GND |
| MF0S4FF3301A50 | 10 | 3,3 kΩ | dzielniki pomiaru napięcia |
| CF1/4W-4K7 | 100 | 4,7 kΩ | filtr krańcówki |
| YR1B1K0CC | 5 | 1 kΩ | krańcówka, baza BC547 |
| MF0S4FF100JA50 | 10 | 10 Ω | bramka IRF4905 |
| CF1/4W-2R2 | 100 | 2,2 Ω | wejście przetwornicy |
| SPT478T200MA250V | 5 | bezpiecznik T200 mA TE5 | 230 V przed transformatorem |
| KEYS3557-2 | 2 | gniazdo bezpiecznika samochodowego, PCB | silnik + logika |
| AMF-10A | 10 | bezpiecznik 10 A, 19 mm | silnik pompy |
| AMF-3A | 10 | bezpiecznik 3 A, 19 mm | logika |
| FLF-902 | 1 | ferryt zatrzaskowy | przewód do pompy |
| XY301VA-2P-5.0-BL | 10 | złącze śrubowe 2-pin, 5 mm | 230 V, YETI, transformator |
| XY301VA-3P-5.0-BL | 2–5 | złącze śrubowe 3-pin, 5 mm | wyjście do pompy (+, −, krańcówka) |
| LAPP-1120751 | 3 m | przewód ÖLFLEX | do pompy |
| S-282105-1 | 1 | zestaw Superseal 1.5, 3-pin, męski (obudowa + styki + uszczelki) | złącze rozłączne pompy |
| S-282087-1 | 1 | zestaw Superseal 1.5, 3-pin, żeński (obudowa + styki + uszczelki) | złącze rozłączne pompy |

Na miejscu (nie kupować): 1000 µF / 35 V Panasonic FR (EEUFR1V102), 470 µF / 16 V (ECA1CM471),
100 Ω (CF1/4W-100R), BC547, 10 nF, przetwornica HW-411, transformator + mostek + przekaźnik HH62P
+ filtr EF 6751 + obudowa (z białego sterownika), diody LED 5 V.

Allegro: Nano USB-C, OLED 1,3" SH1106, enkoder, moduł przekaźników 2-kanałowy, adapter SO8→DIP8,
buzzer aktywny 5 V.

Niepotrzebne: STB (YETI ma sprzętowy termostat awaryjny), MAX6675 + termopara (brak czujnika płomienia).
