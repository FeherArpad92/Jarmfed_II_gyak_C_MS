---
layout: default
title: CAN-kommunikáció
nav_order: 4
---

# CAN-kommunikáció az AT90CAN128-on
{: .no_toc }

A gyakorlaton az ADC-mintát CAN-adatkeretbe csomagoljuk, majd egy másik csomóponttól érkező keretet hardveres szűréssel fogadunk. A példa a [2024/25-ös félév 4. heti programjára]({{ site.github.repository_url }}/blob/254a0400e8849bf7c402d5126aacd050a152f5ee/gyak_1/gyak_1/main.c) és az akkori [CAN-modulra]({{ site.github.repository_url }}/blob/4d5022c85a2b8a3253d335eff51d2e0601e90e30/gyak_1/gyak_1/can.c) épül.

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

## 3. Üzenetobjektumok és regiszterek

A vezérlőnek 15 üzenetobjektuma (*Message Object*, MOb) van, 0-tól 14-ig. Egy MOb saját azonosítót, szűrőt, állapotot és nyolcbájtos adatpuffert tartalmaz. A MOb-regiszterek közös címeken érhetők el. A `CANPAGE = mob << 4` kiválasztja az objektumot, nullázza a bájtindexet és bekapcsolva hagyja az automatikus léptetést.

| Regiszter | Mire használjuk? |
|---|---|
| `CANGCON`, `CANGSTA` | Reset, engedélyezés és a tényleges engedélyezett állapot (`ENFG`) ellenőrzése. |
| `CANPAGE` | MOb-választás és adatbájtindex. |
| `CANIDT1–4`, `CANIDM1–4` | Azonosítócímke és összehasonlító maszk. A maszk 1-es bitjén egyezés kell, a 0-s bitjén az eltérés megengedett. |
| `CANCDMOB` | Üzemmód (`CONMOB[1:0]`: `00` tiltás, `01` adás, `10` vétel, `11` keretpufferes vétel), formátum (`IDE`) és hossz (`DLC`). |
| `CANSTMOB` | Vételkész (`RXOK`), adáskész (`TXOK`), hosszeltérés (`DLCW`) és MOb-hibák. |
| `CANMSG` | A kiválasztott MOb aktuális adatbájtja. Minden hozzáférés után tovább lép a bájtindex, ha `AINC=0`. |
| `CANGIE`, `CANIE1/2` | A CAN eseménytípus és az adott MOb megszakításának engedélyezése. |

### Standard szűrő a `0x011` azonosítóra

Az ID felső nyolc bitje a `CANIDT1` regiszterbe kerül, az alsó három bit a `CANIDT2` 7:5 bitjére. A `0x011` címkéje így `CANIDT1=0x02`, `CANIDT2=0x20`, `CANIDT3=0x00`, `CANIDT4=0x00`. A `CANIDM1–4` maszk `FF E0 00 05`. Az első két bájt mind a 11 ID-bitet ellenőrzi. Az utolsó bájtban az `IDEMSK` és az `RTRMSK` a standard formátumot (`IDE=0`) és az adatkeretet (`RTRTAG=0`) is feltétellé teszi.

Vételkor a beérkező DLC felülírja a beállított DLC-t. A kettő eltérését a `DLCW` jelzi. Az alkalmazás a szoftverben ellenőrizheti, hogy az adott üzenethez megfelelő számú bájt érkezett-e.

## 4. Adás és vétel a gyakorlaton

**Adás.** A régi program a 100 ms-os feladatban a 2-es MOb-bal küldött egy standard `0x7FF` azonosítójú, kétbájtos keretet. Az alsó bájt került előre. Például a `0x02AB` ADC-mintából `AB 02` lesz. Egy szabad adó MOb kiválasztása után töröljük a korábbi állapotot, beírjuk az azonosítót és a `CANMSG`-be egymás után a két bájtot. A `CANCDMOB` végső írása egyszerre állítja be az adási módot, az `IDE` bitet és a DLC-t. A `TXOK` a sikeres adás után áll be.

**Vétel.** A 0-s MOb a standard `0x011` adatkereteket fogadja. Az `RXOK` eseményhez a `CANIE2.IEMOB0`, a `CANGIE.ENRX` és a `CANGIE.ENIT` bitek, valamint az AVR globális megszakításengedélye szükséges. A `CANIT_vect` kezelőben elmentjük a `CANPAGE`-et, kiválasztjuk a 0-s MOb-ot, és `RXOK` esetén kiolvassuk a DLC-t és legfeljebb nyolc adatbájtot. Utána töröljük az állapotjelzést, újraélesítjük a vételt és visszaállítjuk a mentett lapot. A mai példában a főprogram jeleníti meg a vett bájtokat az LCD-n. Az ISR-ben csak a keret átvételéhez szükséges munka marad.

## 5. A projektfeladatok DBC-leírása

A DBC mondja meg, hogy egy azonosítóhoz milyen jelek tartoznak, mely biteken találhatók, hogyan értelmezzük az előjelet és a bájtsorrendet, és hogyan számítjuk ki a fizikai értéket:

```text
fizikai érték = nyers érték × szorzó + eltolás
```

Az órai fogadópróba és a projekt ugyanazt a `0x011` azonosítót használja. A projekt DBC-jében a decimális `17`-es azonosító a **vehicle_control** üzenet, **5 adatbájttal**. A kormányszög jel a 0. bittől indul, 16 bites, előjeles, Intel-bájtsorrendű, a szorzója `0,04`. Ha az első két bájt `64 00`, a nyers érték 100, a fizikai érték 4,0. A teljes projektkerethez az öt bájtot a DBC többi jelének kiosztása szerint is ki kell tölteni. [Projektfeladatok leírása]({{ site.github.repository_url }}/blob/main_2024/projekfeladatok.pdf) · [DBC-fájl]({{ site.github.repository_url }}/blob/main_2024/jarmfed_projektfeladatok_v1.dbc)

## 6. Megoldás és letölthető forrásfájlok

- <a href="{{ '/code/can/main.c' | relative_url }}" download>main.c — a teljes órai megoldás</a>
- <a href="{{ '/code/can/can.c' | relative_url }}" download>can.c — az AT90CAN128 CAN-meghajtója</a>
- <a href="{{ '/code/can/can.h' | relative_url }}" download>can.h — a meghajtó felülete</a>

A Microchip Studio AT90CAN128 projektben cseréld a korábbi `main.c` fájlt az órai változatra, és add hozzá a `can.c` és a `can.h` fájlt. Az előző gyakorlat kész LCD-modulját használd hozzá. [lcd.c]({{ site.github.repository_url }}/blob/ef66fe51a23ffafcbb876526cdfcc57ba6c41ed0/gyak/gyak/lcd.c) · [lcd.h]({{ site.github.repository_url }}/blob/ef66fe51a23ffafcbb876526cdfcc57ba6c41ed0/gyak/gyak/lcd.h)

A Timer0 közel 100 ms-onként ütemezi az ADC-minta küldését. A főprogram az ADC megszakításkezelőjétől átvett 16 bites mintát két bájtra bontja, és a standard `0x7FF` azonosítóval küldi el. Az LCD kizárólag az első sort használja. Körülbelül másodpercenként a következő nézetre vált, a bájtokat egyetlen vett keretből mutatja végig.

| LCD első sora | Jelentés |
|---|---|
| `A 683 RX---` | Az ADC nyers értéke 683, a szűrőnek megfelelő keret még nem érkezett. |
| `A 683 RX011/8` | A vett keret standard ID-ja `0x011`, a hossza 8 bájt. A hossz után megjelenő `!` DLC-eltérést jelez. |
| `RX0 01 02 03 04` | A vett keret 0–3. adatbájtja. |
| `RX4 05 06 07 08` | A vett keret 4–7. adatbájtja. Ez a nézet öt vagy több adatbájtnál jelenik meg. |

**Próba.** Küldj a padon egy standard `0x011` adatkeretet 500 kbit/s sebességen a `01 02 03 04 05 06 07 08` bájtokkal. Az LCD-n jelenjen meg a három fenti vételi nézet. Ötbájtos keretnél az összefoglalóban `/5!`, az utolsó nézetben egy bájt látszik. A buszon közben körülbelül 100 ms-onként megjelenik az ADC-minta a `0x7FF` azonosítón.

<details markdown="1">
<summary>A teljes órai program — main.c</summary>

```c
{% include_relative code/can/main.c %}
```

</details>

<details markdown="1">
<summary>A CAN-meghajtó — can.c</summary>

```c
{% include_relative code/can/can.c %}
```

</details>

<details markdown="1">
<summary>A CAN-meghajtó fejléce — can.h</summary>

```c
{% include_relative code/can/can.h %}
```

</details>

## Ellenőrző kérdések

1. Miért nem küld sikeresen egy magában álló adó?
2. Mekkora a bitidő 500 kbit/s mellett, és hány időkvantum után van a mintavételi pont az órai beállításban?
3. Milyen bájtokat olvasunk, ha `CANPAGE=0x20`, és egymás után kétszer olvasunk a `CANMSG`-ből?
4. Miért kell a 0-s MOb-ot újból vételre állítani `RXOK` után?
5. Melyik DBC-mező dönti el, hogy egy nyers értéket előjeles számként értelmezünk-e?

**Adatlap:** Atmel, *AT90CAN32/64/128*, 7679H–CAN–08/08, 19. fejezet (234–268. o.). A MOb-ok és a szűrő a 19.5. szakaszban, a regiszterek a 19.10–19.11. szakaszokban, az időzítési példák a 267–268. oldalon találhatók.
