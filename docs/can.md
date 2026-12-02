---
layout: default
title: CAN-kommunikáció
nav_order: 4
---

# CAN-kommunikáció az AT90CAN128-on
{: .no_toc }

A gyakorlaton az AT90CAN128 ADC0 mintáját az LCD első sorában jelenítjük meg, és körülbelül 100 ms-onként elküldjük egy Vector CAN-interfésznek. CANalyzerben vagy CANoe-ban először a keret nyers bájtjait nézzük meg, majd a projekt-DBC egy helyi másolatában, a CANdb++ Editorban felvesszük az ADC-jelet, és megjelenítjük számmal és grafikonon. Ezután a Vector felől küldött keretet is kiolvassuk a panelen.

Az adási példa a [2024/25-ös félév 4. heti programjának](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/254a0400e8849bf7c402d5126aacd050a152f5ee/gyak_1/gyak_1/main.c) ADC-küldésére épül.

## Tartalomjegyzék
{: .no_toc .text-delta }

1. TOC
{:toc}

## 1. A vezérlőtől a buszig

A CAN (*Controller Area Network*) több csomópont közös, üzenetalapú busza. A keret azonosítója az üzenetet jelöli, és részt vesz a buszhoz jutás eldöntésében. Az AT90CAN128 **klasszikus CAN**-vezérlője egy adatkeretben legfeljebb 8 adatbájtot kezel.

| Elem | Feladat |
|---|---|
| Alkalmazás | Kiválasztja az azonosítót, előállítja és értelmezi az adatbájtokat. |
| AT90CAN128 CAN-vezérlő | Keretet állít össze, arbitrál, CRC-t ellenőriz, szűr és jelzi az eseményeket. |
| Külső CAN-adóvevő | Az AT90CAN128 `PD5/TXCAN` és `PD6/RXCAN` logikai jeleit a `CAN_H` és `CAN_L` differenciális buszhoz illeszti. |

Nagy sebességű CAN-nél a busz két fizikai végén egy-egy 120 Ω-os lezárás van. Az aktív csomópontok bitsebességének egyeznie kell. Sikeres adáshoz legalább egy másik aktív csomópont nyugtája szükséges. Egy csak figyelő üzemmódban működő analizátor nem küld ACK-ot.

### Az adatkeret és az arbitráció

| Mező | Szerep |
|---|---|
| SOF | A keret kezdete. |
| Arbitráció | Az azonosító 11 bites (standard) vagy 29 bites (kiterjesztett). A kerettípust az RTR bit is megkülönbözteti. |
| Vezérlőmező és DLC | A DLC az adatmező hosszát kódolja. Az órai példákban 0–8 bájtot használunk. |
| Adatmező | Az alkalmazás által küldött nyers bájtok. |
| CRC, ACK, EOF | Hibaellenőrzés, buszszintű nyugtázás és a keret vége. |

A domináns 0 felülírja a recesszív 1-et. Az arbitráció alatt az a csomópont, amely recesszívet küld, de dominánsat olvas vissza, elengedi a buszt és vételre vált. Két azonos formátumú adatkeret közül ezért a kisebb azonosítójú élvez elsőbbséget. A szűrés az alkalmazásnak átadott kereteket választja ki. Érvényes keretet a normál üzemű fogadó a helyi MOb-szűrés eredményétől függetlenül nyugtázhat.

## 2. Bitidő és mintavétel

A bitidő időkvantumokból (TQ) áll. A mintavételi pont a `PHS1` végén van, vagyis a `SYNC + PRS + PHS1` szakaszok után. A `CANBT1–3` mezői a tényleges osztónál és az időtartamoknál eggyel kisebb értéket tárolnak.

| Regiszter | Órai érték | Jelentés |
|---|---:|---|
| `CANBT1` | `0x02` | `BRP = 1`, tehát az előosztó 2. |
| `CANBT2` | `0x04` | `SJW = 0` → 1 TQ, `PRS = 2` → 3 TQ. |
| `CANBT3` | `0x13` | `PHS1 = 1` → 2 TQ, `PHS2 = 1` → 2 TQ, `SMP = 1` → három mintából többségi döntés. |

```text
TQ = (BRP + 1) / f_CLKIO = 2 / 8 MHz = 0,25 µs
T_bit = (1 + 3 + 2 + 2) × TQ = 2 µs
Bitsebesség = 1 / T_bit = 500 kbit/s
Mintavételi pont = (1 + 3 + 2) / 8 = 75%
```

A beállítás a tényleges 8 MHz-es I/O-órajelre érvényes. A C-ben megadott `F_CPU` makró nem állítja át a hardver órajelét. Az adatlap 19-2. táblázatában mindig az órajel és a kívánt bitsebesség közös sorát kell megkeresni.

## 3. Az ADC-minta küldése

A vezérlőnek 15 üzenetobjektuma (*Message Object*, MOb) van, 0-tól 14-ig. A közös MOb-regiszterek közül a `CANPAGE = 0x20` a 2-es MOb-ot választja, a bájtindexet nullázza és engedélyezve hagyja az automatikus léptetést.

| Regiszter | Használat a példában |
|---|---|
| `CANGCON`, `CANGSTA` | Reset, engedélyezés és az `ENFG` aktív állapot ellenőrzése. |
| `CANEN2` | Az `ENMOB2` bit mutatja, van-e még függő adás. |
| `CANPAGE` | A 2-es MOb és az első adatbájt kiválasztása. |
| `CANIDT1–4` | Az azonosító címkéje. A standard `0x7FF` azonosító a `FF E0 00 00` bájtokra kerül. |
| `CANMSG` | Az ADC-minta alsó, majd felső bájtja. A bájtindex minden írás után lép. |
| `CANCDMOB` | Az adást indító írás egyszerre állítja be a módot (`CONMOB=01`), a standard formátumot (`IDE=0`) és a hosszt (`DLC=2`). |
| `CANSTMOB` | A `TXOK` sikeres adás után áll be. Az alkalmazás a következő próbánál a MOb foglaltságát ellenőrzi. |

Az ADC megszakításkezelő tárolja a 10 bites mintát. A főprogram egy közös másolatból frissíti az LCD-t és tölti fel a CAN-adatmezőt, így egy minta mindkét helyen ugyanazt az értéket jelenti. A Timer0 tíz időzítőeseményenként ad jelet a feladathoz. Az ADC nyers értéke 0–1023.

```c
uint8_t data[] = {(uint8_t)sample, (uint8_t)(sample >> 8)};
CAN_SendMob(2u, 0x7FFu, 0u, sizeof data, data);
```

A `0x02AB` minta decimálisan **683**. A Trace ablakban az adatmező `AB 02`, az LCD első sorában pedig `ADC:  683` vagy a vételi összefoglalóban `A 683`.

## 4. Órai feladat a CANdb++ Editorban

Nyisd meg az [eredeti projekt-DBC](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/jarmfed_projektfeladatok_v1.dbc) helyi másolatát. A meglévő üzenetek mellé vedd fel az ADC-üzenetet, majd rendeld hozzá a nyers ADC-jelet. Az üzenetazonosítót és a DLC-t a Trace-ből, a jel bithelyét és bájtsorrendjét a küldő C-kódjából olvasd ki. A CANdb++ **Layout** nézetében ellenőrizd, hogy a 10 bites jel a két bájt megfelelő bitjeire került.

Az `AB 02` bájtokból az egyszerű számítás `0xAB + 256 × 0x02 = 683`. Ugyanezt a mintát figyeld meg a nyers és a dekódolt nézetben.

## 5. Mit nézzünk meg a Vectorban?

1. **Élő mérés.** CANalyzerben vagy CANoe-ban rendeld a konfiguráció CAN-csatornáját a ténylegesen bekötött Vector hardvercsatornához. A **Hardware → Network Hardware** beállításnál válaszd a klasszikus CAN-t, **500 kbit/s** sebességgel és normál üzemmódban. Kétcsomópontos próba esetén a Vector adja az ACK-ot, ezért a csak figyelő *Silent* mód nem megfelelő.
2. **Trace, nyers nézet.** Indíts mérést, szűrj a `0x7FF` azonosítóra, és mutasd meg a **Channel**, **ID**, **DLC**, **Data** mezőket. A kétbájtos keret nagyjából 100 ms-onként jelenik meg. A Vector oldaláról ez vétel (**Rx**).
3. **A helyi DBC használata.** Állítsd le a mérést, végezd el a CANdb++ feladatot, majd rendeld az órán szerkesztett helyi másolatot a mért CAN-csatornához. CANoe-ban válaszd a megfelelő hálózatot a **Simulation Setup** nézetben. CANalyzerben nyisd meg az **Analysis & Stimulation → Database Management** ablakot, és a megfelelő CAN-csatornán add hozzá a helyi DBC-t. Ha a csatornához már az eredeti fájl van rendelve, annak helyére válaszd a szerkesztett másolatot. Indítsd újra a mérést.
4. **Jel és grafikon.** A **Trace** ablakban keresd az `ADC_Measurement` üzenetet. A **Data** vagy **Graphics** ablakban a jelválasztóval add hozzá az `ADC_Measurement → ADC_raw` jelet. Állítsd a potenciométert lassan. Az LCD nyers száma és a Vectorban dekódolt érték egyezik ugyanannál a mintánál, a Graphics ablak pedig az időbeli változást mutatja.

Ha a nyers keret látszik, de a jel neve nem, ellenőrizd a DBC csatornáját és az ID standard formátumát. Ha keret sincs, kezdd a Vector csatornakiosztásával, a bitsebességgel, az aktív üzemmóddal és a kábelezéssel.

[Vector csatorna-beállítás és Trace](https://support.vector.com/kb?id=kb_article_view&spa=1&sys_kb_id=f1177e831b0aac5099dfa64f2e4bcb2e&sysparm_article=KB0011439) · [DBC hozzárendelése hálózathoz CANoe-ban](https://support.vector.com/kb?id=kb_article_view&sysparm_article=KB0012338) · [Vector CANalyzer bevezető](https://www.vector.com/dam/jcr%3Aca5c0db1-1239-4063-bce1-456fe9b053c4/CANalyzer_ForBeginners_A4.2026-09-09-06-08-42.pdf)

## 6. CAN-vétel a Vector felől

A `main.c` az inicializáláskor a `CAN_ReceiveEnableMob(0u, 0x011u, 0u, 5u)` hívással készíti elő a vételt. A 0-s MOb a standard `0x011` adatkeretet fogadja. Ez az eredeti projekt-DBC-ben a `vehicle_control` üzenet, **DLC 5**. A `CANIDT1–4` címke `02 20 00 00`, a `CANIDM1–4` maszk `FF E0 00 05`. Az utolsó maszkbájt az `IDE` és az `RTR` egyezését is megköveteli.

A `main.c`-ben található `CANIT_vect` kezelő elmenti a `CANPAGE`-et, kiválasztja a 0-s MOb-ot, majd `RXOK` esetén kiolvassa a DLC-t és a `CANMSG` adatbájtjait. A vétel után a `CAN_ReceiveEnableMob()` hívással újraélesíti a MOb-ot, és visszaállítja a korábbi lapot. A főprogram a `can_take_rx()` függvénnyel veszi át a legutóbbi keretet.

**Próba.** A Vector **Interactive Generator** ablakából küldj standard `0x011` adatkeretet, DLC 5-tel, `01 02 03 04 05` adatmezővel. A panel első LCD-sora körülbelül másodpercenként vált az összefoglaló és a vett bájtok között:

```text
A 683 RX011/5
RX0 01 02 03 04
RX4 05
```

A `683` a példa ADC-értéke. A DLC utáni `!` a várt 5 bájttól eltérő DLC-t jelzi. A panel továbbra is küldi az ADC-mintát a `0x7FF` azonosítón.

## 7. Megoldás és letölthető fájlok

- [main.c — a teljes órai program](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/main.c)
- [can.c — CAN_SendMob és CAN_ReceiveEnableMob](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/can.c)
- [can.h — a meghajtó fejléce](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/can.h)
- [jarmfed_projektfeladatok_v1.dbc — az eredeti projektadatbázis](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/jarmfed_projektfeladatok_v1.dbc)

Microchip Studio alatt a `main.c`, `can.c` és `can.h` fájlokhoz az előző gyakorlat LCD-modulja kell. [lcd.c](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/ef66fe51a23ffafcbb876526cdfcc57ba6c41ed0/gyak/gyak/lcd.c) · [lcd.h](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/ef66fe51a23ffafcbb876526cdfcc57ba6c41ed0/gyak/gyak/lcd.h)

## Ellenőrző kérdések

1. Miért kétbájtos a keret, ha az ADC csak 10 bites?
2. Melyik üzenetazonosító és milyen beállítás köti össze a Trace keretét a DBC-vel?
3. Milyen nyers bájtokat és milyen `ADC_raw` értéket kell látni a legnagyobb, 1023-as ADC-kódnál?

**Adatlap:** Atmel, *AT90CAN32/64/128*, 7679H–CAN–08/08, 19. fejezet (234–268. o.).
