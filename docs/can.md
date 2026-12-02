---
layout: default
title: CAN-hálózatok és DBC
nav_order: 4
---

# CAN-hálózatok és DBC
{: .no_toc }

A `gyak` projekt a [2024-es órai programra](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/9f49e72795c9bdf02927dc3f540da804a99d7324/gyak_1/gyak_1/main.c) épül. Az AT90CAN128 az ADC0 feszültségét az LCD-re írja, a nyers mintát két bájtban elküldi a Vectornak, a Vectortól kapott CAN-keret azonosítóját és adatbájtjait pedig UART-on írja ki.

**Forrásfájlok:** [main.c](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/gyak/gyak/main.c) · [can.c](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/gyak/gyak/can.c) · [can.h](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/gyak/gyak/can.h) · [gyak.atsln](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/main_2026/gyak/gyak.atsln)

## Tartalomjegyzék
{: .no_toc .text-delta }

1. TOC
{:toc}

## 1. CAN-keretek és bitidő

A klasszikus CAN adatkeret 11 bites standard vagy 29 bites kiterjesztett azonosítót és legfeljebb nyolc adatbájtot hordoz. Az azonosító az üzenetet jelöli, és részt vesz az arbitrációban. A domináns 0 felülírja a recesszív 1-et, így azonos formátumú adatkeretek közül a kisebb azonosítójú jut előbb a buszhoz. Az `IDE` bit az ID-formátumot, az `RTR` bit az adatkeretet és a távoli kérést különbözteti meg. A DLC adja meg az adatmező hosszát.

A mikrovezérlő `PD5/TXCAN` és `PD6/RXCAN` lába a külső CAN-adóvevő logikai oldalára csatlakozik. A panel és a Vector között az adóvevők `CAN_H` és `CAN_L` jeleit kötjük össze közös földdel. A nagy sebességű busz két végén egy-egy 120 Ω-os lezárás van. A Vector legyen normál üzemmódban, így kétcsomópontos mérésnél nyugtázza a panel keretét.

A `can_init()` 8 MHz-es I/O-órajelhez az adatlap 19-2. táblázatának 500 kbit/s-os beállítását használja.

| Regiszter | Érték | Bitidőzítés |
|---|---:|---|
| `CANBT1` | `0x02` | `BRP=1`, ezért az előosztás kétszeres, egy időkvantum 0,25 µs. |
| `CANBT2` | `0x04` | A terjedési szakasz 3 időkvantum, az újraszinkronizálási tartomány 1 időkvantum. |
| `CANBT3` | `0x13` | Mindkét fázisszakasz 2 időkvantum. Az `SMP=1` három mintából többségi döntést használ. |

A rögzített, egy időkvantumos szinkronszakasszal együtt a bitidő `(1 + 3 + 2 + 2) × 0,25 µs = 2 µs`. Ez **500 kbit/s**, a névleges mintavételi pont a hatodik időkvantum végén, 75%-nál van.

## 2. A can.h felülete

A `main.c` a `#include "can.h"` sorral látja a függvénydeklarációkat. A `CAN_H_` fejlécőr megakadályozza, hogy ugyanabban a fordítási egységben a fejléc tartalmát többször dolgozza fel a fordító. Az `<inttypes.h>` adja a fix szélességű `uint8_t` és `uint32_t` típusokat. A `TRUE` és `FALSE` az órai példában az ID-formátum kiválasztására is szolgál. A függvények törzse a külön fordított `can.c` fájlban van, amelyet a `gyak.cproj` is tartalmaz.

```c
void can_init(void);
void CAN_ReceiveEnableMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc);
void CAN_SendMob(uint8_t page, uint32_t id, uint8_t extended, uint8_t dlc, uint8_t *data);
```

| Paraméter | Mit adunk át? |
|---|---|
| `page` | A kiválasztott üzenetobjektum, azaz MOb száma, 0–14. |
| `id` | A CAN-azonosító. Az órai adás `0x7FF`, a vétel `0x011`. |
| `extended` | `FALSE` a 11 bites standard, `TRUE` a 29 bites kiterjesztett formátumhoz. |
| `dlc` | Adásnál a küldendő bájtok száma, vételnél a várt DLC. |
| `data` | Az adási tömb címe. Az első `dlc` elemet a függvény sorrendben másolja a MOb-ba. |

## 3. A can.c működése

### can_init()

A kód az `ENASTB` bit beírásával engedélyezést kér a CAN-vezérlőtől. A `CANGIE.ENRX` a vételi eseményt, a `CANIE2.IEMOB0` a 0-s MOb megszakítását választja ki. Ezután beállítja a bitidőzítést, majd a 0–14 közötti MOb-okon végiglépve nullázza többek között a vezérlő-, állapot-, címke- és maszkregisztereket. A függvény végén a `CANGIE.ENIT` engedi át a CAN-megszakításokat. A főprogram a vétel beállítása után hívja a `sei()`-t.

A `CANPAGE = page << 4` utasítás a felső négy biten kiválasztja a MOb-ot. Az alsó négy bit nulla, ezért az adatindex 0, az automatikus léptetés pedig aktív. Az egymást követő `CANMSG` hozzáférések így sorban a MOb adatbájtjaihoz jutnak.

### CAN_SendMob()

1. Kiválasztja az adáshoz kapott MOb-ot a `CANPAGE`-ben, és törli a korábbi állapotot a `CANSTMOB`-ban.
2. A `CANIDT1–4` regiszterekbe írja az ID-t. Standard módban az `id >> 3` adja a `CANIDT1` nyolc bitjét, az `id << 5` alsó bájtja a `CANIDT2` felső három bitjét. Ezért a `0x7FF` azonosítónál `CANIDT1=0xFF`, `CANIDT2=0xE0`. A 29 bites címke a négy regiszterben az `id >> 21`, `id >> 13`, `id >> 5` és `id << 3` alsó bájtjaiból áll.
3. A `for` ciklus a `data[0]` elemtől kezdve a `CANMSG`-be írja a bájtokat. A bájtindexet a hardver lépteti.
4. A `CANCDMOB = (1 << CONMOB0) | dlc` írás adási módba kapcsolja a MOb-ot, és elindítja a műveletet. A befejezést a hardver `TXOK` bittel jelzi.

A főprogram a 100 ms-os feladatban a korábbi órai hívást használja:

```c
can_tx_data[0] = ad_value;
can_tx_data[1] = ad_value >> 8;
CAN_SendMob(2, 0x000007FF, FALSE, 2, can_tx_data);
```

Ha az ADC-minta `0x02AB`, az alsó bájt `AB`, a felső `02`. A Vector Trace ablakában a standard `0x7FF` keret adatmezője így `AB 02`.

A forrásban a `CANCDMOB |= (extended << IDE)` a végső teljes regiszterírás előtt van. A végső írás az IDE-t nullára állítja, így a függvény `extended=TRUE` esetén is standard keretet indít. Az órai hívás eleve `FALSE`-t ad át. Ez a két egymás utáni sor jó példa arra, hogyan ír felül egy teljes regiszterírás egy korábban beállított bitet.

### CAN_ReceiveEnableMob()

1. Kiválasztja a fogadásra szánt MOb-ot, és a `CANSTMOB` nullázásával törli a korábbi állapotot.
2. A forrás mind a négy `CANIDM` regiszterbe `0xFF`-et ír. A maszk az érvényes ID-biteken egyezést követel. Az utolsó maszkregiszter `IDEMSK` és `RTRMSK` bitje a formátumot és az adatkeret típust is ellenőrzi.
3. Az ID-címkét a `CANIDT1–4` regiszterekbe írja ugyanazzal az eltolással, mint az adásnál. A `0x011` standard ID-nál `CANIDT1=0x02` és `CANIDT2=0x20`.
4. A végső `CANCDMOB`-írásban a `CONMOB1` vételre kapcsolja a MOb-ot. Ugyanez az írás adja meg az IDE bitet és a várt DLC-t.

A `CAN_ReceiveEnableMob(0, can_rx_id, can_rx_extended_id, 8)` hívás inicializáláskor és minden sikeres vétel után előkészíti a 0-s MOb-ot. A nyolc a várt DLC. A ténylegesen érkező DLC a keret után olvasható ki, és eltéréskor a `DLCW` bit jelezheti a különbséget.

### A vett keret kiolvasása a main.c-ben

A `CANIT_vect` kezelő elmenti a `CANPAGE`-et, majd a 0-s MOb-on ellenőrzi az `RXOK` bitet. A `CANCDMOB & 0x0F` adja a vett DLC-t. A kód legfeljebb nyolc adatbájtot olvas a `CANMSG`-ből a `can_rx_data` tömbbe, majd ebben a sorrendben törli a vételkész jelzőt és élesíti újra a MOb-ot:

```c
CANSTMOB &= ~(1<<RXOK);
CAN_ReceiveEnableMob(0, can_rx_id, can_rx_extended_id, 8);
```

Sikeres vételnél az ISR beállítja a `can_msg_received` jelzőt, és átbillenti a PA7 kimenetet. Végül visszaállítja a korábbi `CANPAGE`-et, így az adó MOb és az éppen használt bájtindex is helyreáll. A 100 ms-os feladat a jelző alapján írja ki az azonosítót, a hosszt és az adatbájtokat az UART0-ra, **9600 baud, 8N1** beállítással. Az LCD első sorában az ADC feszültsége látható.

## 4. Kipróbálás a Vectorban

1. Rendeld a bekötött Vector hardvercsatornát a CANalyzer vagy a CANoe konfigurációjához. Állítsd klasszikus CAN-re, **500 kbit/s**, normál módba.
2. Indítsd el a mérést. A **Trace** ablakban keresd a standard `0x7FF` azonosítót, `Rx` irányban, DLC 2-vel. Az ADC változását a két adatbájton és az LCD feszültségértékén is figyeld meg.
3. A **CAN Interactive Generator** segítségével küldj standard `0x011` adatkeretet, DLC 8-cal és `01 02 03 04 05 06 07 08` adatmezővel. A Trace a Vector oldalán `Tx` irányt mutat, a panel UART-ján pedig megjelenik az ID, a hossz és mind a nyolc bájt.
4. Nyisd meg az eredeti [projekt-DBC](https://github.com/FeherArpad92/Jarmfed_II_gyak_C_MS/blob/9f49e72795c9bdf02927dc3f540da804a99d7324/jarmfed_projektfeladatok_v1.dbc) helyi másolatát a **CANdb++ Editorban**. Az órán a meglévő üzenetek mellé vedd fel az ADC üzenetét és jelét. A Trace-ből olvasd ki az ID-t és a DLC-t, a C-kódból állapítsd meg a bájtsorrendet és a jel helyét. A `0x011` ID a projektben már a DLC 5 hosszúságú `vehicle_control` üzenethez tartozik.
5. Rendeld a szerkesztett helyi DBC-t a mért csatornához. Add hozzá a felvett ADC-jelet a **Data** vagy **Graphics** ablakhoz. Az `AB 02` adatmezőből a nyers szám `0xAB + 256 × 0x02 = 683`.

[Vector: CANdb++ Editor, üzenet és jel felvétele](https://support.vector.com/sys_attachment.do?sys_id=b1d992aa1bcca094d2cd97de1d4bcb4b#page=3) · [Vector: CANalyzer beállítása és Trace](https://www.vector.com/dam/jcr%3Aca5c0db1-1239-4063-bce1-456fe9b053c4/CANalyzer_ForBeginners_A4.2026-09-09-06-08-42.pdf#page=20)

**Adatlap:** Atmel, *AT90CAN32/64/128*, 7679H–CAN–08/08, 19. fejezet. Az üzenetobjektumok és a szűrő a 19.5. szakaszban, a regiszterek a 19.10–19.11. szakaszban, az 500 kbit/s-os példa a 19-2. táblázatban (268. oldal) található.
