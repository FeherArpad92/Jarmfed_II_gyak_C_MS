---
layout: default
title: CAN-kommunikáció
nav_order: 4
---

# CAN-kommunikáció az AT90CAN128-on
{: .no_toc }

A megoldás a [2024-es, 4. heti CAN-gyakorlatot](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/254a0400e8849bf7c402d5126aacd050a152f5ee/gyak_1/gyak_1/main.c) követi. A panel körülbelül 100 ms-onként küldi az ADC0 mintáját a 2-es MOb-bal, a 0-s MOb pedig a Vector felől érkező keretet fogadja. Az ADC-érték és a vett bájtok az LCD első során jelennek meg.

**[Teljes C-megoldás](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/main.c)** · **[CAN_SendMob](#can_sendmob)** · **[CAN_ReceiveEnableMob](#can_receiveenablemob)**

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

## 3. A 2024-es CAN-meghajtó használata

A vezérlő 15 üzenetobjektuma (*Message Object*, MOb) a 0–14 sorszámot kapja. Az üzenetobjektumok ugyanazokon a regisztercímeken érhetők el. A `CANPAGE = page << 4` kiválasztja a MOb-ot, nullázza az adatbájt indexét, és az automatikus léptetést engedélyező állapotba teszi az `AINC` bitet. Minden `CANMSG` hozzáférés után a hardver a következő adatbájtra lép.

A `can_init()` szoftveresen reseteli a perifériát, beállítja a bitidőzítést, és mind a 15 MOb-ot tiltott állapotba teszi. A vételi megszakításhoz a `CANIE2.IEMOB0`, a `CANGIE.ENRX` és a `CANGIE.ENIT` biteket engedélyezi, majd elindítja a CAN-vezérlőt. A főprogram beállítja a fogadást és meghívja a `sei()`-t.

| Órai művelet | MOb | Standard ID | DLC |
|---|---:|---:|---:|
| ADC-minta adása a Vectornak | 2 | `0x7FF` | 2 |
| Adatkeret fogadása a Vectorból | 0 | `0x011` | 8 a 2024-es órai példában |

### CAN_SendMob

```c
void CAN_SendMob(uint8_t page, uint32_t id, uint8_t extended,
                 uint8_t dlc, uint8_t *data);
```

| Paraméter | Jelentés az adásnál |
|---|---|
| `page` | Az adó MOb száma, 0–14. Az órai hívásban 2. |
| `id` | A keret azonosítója. Standard módban 11 bites, kiterjesztett módban 29 bites. |
| `extended` | `FALSE` a standard, `TRUE` a kiterjesztett kerethez. |
| `dlc` | A küldendő adatbájtok száma, 0–8. |
| `data` | A bájtokat tartalmazó tömb. A függvény az első `dlc` elemet küldi, index szerinti sorrendben. |

1. Ellenőrzi a paramétereket, az `ENFG` aktív állapotot és a kiválasztott MOb foglaltságát. A 0–7-es sorszám a `CANEN2`, a 8–14-es a `CANEN1` regiszterhez tartozik. Foglalt MOb esetén az adott minta kimarad.
2. Elmenti a `CANPAGE`-et, kiválasztja az adó MOb-ot, és törli a korábbi `CANSTMOB` állapotot.
3. Beírja az ID-t a `CANIDT1–4` regiszterekbe. Standard ID-nál a felső nyolc bit a `CANIDT1`-be kerül (`id >> 3`), az alsó három bit a `CANIDT2` felső három helyére (`id << 5` alsó bájtja). A `0x7FF` címkéje ezért `FF E0 00 00`. Kiterjesztett ID-nál a négy bájthoz tartozó eltolások rendre `>> 21`, `>> 13`, `>> 5`, `<< 3`. Az `RTRTAG` nulla, mert adatkeretet küldünk.
4. Sorban beírja az adatbájtokat a `CANMSG`-be. Csak ezután írja a `CANCDMOB`-ba a `CONMOB=01` adási módot, az `IDE` formátumbitet és a DLC-t, egyetlen írással. A periféria innen önállóan intézi az arbitrációt és az adást. A sikeres adást a MOb `TXOK` bitje jelzi.
5. Visszaállítja a mentett `CANPAGE`-et. A vételi ISR is elmenti és visszaállítja a lapot, így az adó bájtindexe megszakítás közben megmarad.

```c
uint8_t can_tx_data[] = {(uint8_t)sample, (uint8_t)(sample >> 8)};
CAN_SendMob(2u, 0x7FFu, FALSE, 2u, can_tx_data);
```

A `0x02AB` ADC-minta a buszon `AB 02`, az LCD-n és az órán felvett DBC-jelként **683**.

### CAN_ReceiveEnableMob

```c
void CAN_ReceiveEnableMob(uint8_t page, uint32_t id,
                          uint8_t extended, uint8_t dlc);
```

A `page` a fogadó MOb száma, az `id` és az `extended` a szűrni kívánt keret azonosítója és formátuma. A `dlc` a **várt hossz**, amelyhez a vezérlő a ténylegesen beérkezett DLC-t viszonyítja. Eltérésnél a `DLCW` bit jelez, miközben az ID alapján megfelelő keret fogadható.

1. A függvény kiválasztja a MOb-ot, ideiglenesen tiltja, majd törli a korábbi állapotot.
2. Megírja az ID-címkét és az összehasonlítás maszkját. A standard `0x011` címkéje `02 20 00 00`, a hozzá tartozó maszk `FF E0 00 05`. Az 1-es ID-maszkbitek egyezést követelnek. Az utolsó bájtban a `RTRMSK` az adatkeretet, az `IDEMSK` a standard formátumot is kikényszeríti. Kiterjesztett ID-nál a maszk `FF FF FF FD`.
3. A `CANCDMOB` végső írása `CONMOB=10` vételi módot állít be az `IDE` és a várt DLC mellett. Ez élesíti a vételt.

```c
CAN_ReceiveEnableMob(0u, 0x011u, FALSE, 8u);
```

A fenti hívás előkészíti a MOb-ot. A beérkezett keretet a `main.c`-ben lévő **`ISR(CANIT_vect)`** dolgozza fel. Belépéskor elmenti a `CANPAGE`-et, majd a 0-s MOb-on ellenőrzi az `RXOK` bitet. A tényleges DLC a `CANCDMOB` alsó négy bitjéből olvasható ki. Az ISR legfeljebb nyolcszor olvassa a `CANMSG`-et, majd ugyanazzal a `CAN_ReceiveEnableMob()` hívással újraélesíti a vételt. Az LCD-t a főprogram írja a megszakításból átvett keret alapján.

A forrás megőrzi a [2024-es meghajtó](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/4d5022c85a2b8a3253d335eff51d2e0601e90e30/gyak_1/gyak_1/can.c) függvényneveit, MOb-kiosztását és ID-eltolásait. A javított változat az IDE bitet az adást indító írásba teszi, nullázza a fenntartott maszkbiteket, és megőrzi a közös lapmutatót.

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

## 6. Vételi próba a Vectorból

A Vector **Interactive Generator** ablakából küldj standard `0x011` adatkeretet, DLC 8-cal, `01 02 03 04 05 06 07 08` adatmezővel. A panel első LCD-sora az összefoglaló és a vett bájtok között vált:

```text
A 683 RX011/8
RX0 01 02 03 04
RX4 05 06 07 08
```

Az eredeti projekt-DBC-ben ugyanaz a `0x011` ID a **vehicle_control** üzenethez tartozik, DLC 5-tel. Ha ezt küldöd, az LCD `/5!` jelzéssel mutatja a várt 8 bájttól eltérő hosszt. A vett öt bájt megjelenik.

## Megoldás és forrásfájlok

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
