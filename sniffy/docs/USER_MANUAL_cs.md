# Uživatelský manuál Sniffy

> Tento manuál vychází z dostupného kódu, UI a dokumentace v repozitářích Sniffy k 24. 5. 2026.
>
> Rozsah: pokrývá desktopovou aplikaci Sniffy, připojení zařízení, přihlášení, firmware, session, měřicí a generační moduly a volitelnou pokročilou automatizaci přes Agent Bridge a sniffy-mcp.

![I am Sniffy the Squirrel, and I will be your companion](assets/images/low_poly_squirrel.png){.manual-scale--90}

## Právní doložka a autorská práva

Produkt vytváří, spravuje a poskytuje firma Cortigile, s.r.o.

© 2026 Cortigile, s.r.o. Všechna práva vyhrazena.
Žádná část tohoto dokumentu nesmí být reprodukována bez souhlasu autorů. Názvy produktů nebo technologií zmíněných v textu (např. STM32, Windows, Linux) mohou být chráněnými ochrannými známkami příslušných vlastníků.

**Zřeknutí se odpovědnosti:** Tento software a související firmware nástroje jsou poskytovány "tak jak jsou", bez jakýchkoliv záruk. Autoři nenesou odpovědnost za případné škody způsobené na vašem hardwaru, připojených zařízeních, měřených obvodech nebo počítači v důsledku použití těchto nástrojů. Práce s měřicí technikou a neizolovaným rozhraním vyžaduje odbornou obezřetnost uživatele.

## Důležitá bezpečnostní upozornění

Tento manuál popisuje práci se zařízením, které přímo interaguje s vnějšími elektronickými a elektrickými obvody:

- **Galvanické oddělení:** Standardní vývojové desky STM32 Nucleo připojené přes USB *nemají* měřicí obvody galvanicky oddělené od počítače. Chybné zapojení sond nebo zavlečení cizího přepětí na vstupy může zničit mikrokontrolér, USB port nebo celý počítač.
- **Limity napětí a zátěže:** Ujistěte se, že nepřekračujete maximální povolené napětí na měřicích vstupních pinech (zpravidla max. 3.3V, nebo do 5V u tolerantních pinů podle dokumentace konkrétního MCU). Dbejte také na dodržování maximálního proudového odběru na použitých propojovacích kabelech a pinech při generování a spínání napětí (Voltage source, Arb. generator atd.).
- **Zkraty a přetížení:** Vyvarujte se zkratům při propojování generujících výstupů se vstupy nebo měřeným napájením. Pokud si nejste vědomi potenciálu obvodu, piny a sondy nejprve odpojte. 

Před použitím vždy ověřte rozvržení pinů a specifikace příslušné Nucleo desky v první záložce modulu *Device*.

## 1. Co je Sniffy

Sniffy je desktopová aplikace pro STM32 Nucleo desky, která z připojeného hardware dělá laboratorní přístroj s více moduly. Podle nahraného firmware a schopností konkrétní desky umí zejména:

- rozpoznat připojenou desku a zobrazit její parametry,
- pracovat jako osciloskop,
- měřit frekvenci, periodu a časové intervaly,
- měřit napětí a logovat je do souboru,
- generovat synchronní PWM,
- generovat analogové průběhy,
- generovat digitální patterny včetně UART, SPI a I2C scénářů,
- nastavovat analogové DC výstupy,
- ukládat a obnovovat pracovní session,
- ovládat aplikaci i z externího AI/skriptovacího klienta.

Ne všechny funkce musí být aktivní na každé desce. Aplikace si při připojení čte konfiguraci zařízení a podle ní zpřístupní pouze kompatibilní moduly a parametry.

### Jak je manuál napsaný

Tento manuál je záměrně psaný prakticky:

- názvy tlačítek a stránek odpovídají tomu, co uživatel opravdu vidí v aplikaci,
- nejdřív vysvětluje běžný pracovní postup a teprve potom doplňuje pokročilejší detaily,
- u důležitých míst počítá se screenshoty,
- tam, kde se možnosti liší podle konkrétní desky, to říká otevřeně místo obecných slibů.

### Pro koho je určen

Tento manuál popisuje pouze funkce a případy použití spojené se zařízením Sniffy. Nejde o obecný výukový manuál laboratorních přístrojů a předpokládá zkušenější uživatele.

Záměrně proto nerozebírá úplné základy, například obecnou teorii režimů spouštění osciloskopu nebo chování periferií MCU. Sniffy navíc běží na různých jednočipových MCU, takže některé funkce jsou z principu kompromisem mezi schopnostmi přístroje a omezeným výkonem konkrétního hardware.

### Použité pojmy

- deska: fyzická STM32 Nucleo deska připojená k počítači,
- modul: jedna funkční část aplikace, například Oscilloscope nebo Voltmeter,
- session: uložené rozložení oken a nastavení modulů,
- pinout: grafické zobrazení pinů desky a jejich funkcí,
- demo mode: omezený režim, kdy zařízení neběží v plně ověřeném stavu.

## 2. Co budete potřebovat

### Hardware

- kompatibilní STM32 Nucleo desku s nahraným Sniffy firmware,
- USB připojení k PC,
- podle použitého modulu i připojený měřený nebo generovaný obvod.

### Software

- Windows nebo Linux,
- nainstalovanou aplikaci Sniffy,
- na Windows ST-Link ovladač, pokud ještě není v systému,
- připojení k internetu pro stažení firmwaru a účet na sniffylab.com pro licencovaný firmware.

### Ovladače a oprávnění

- Windows: pokud jste na PC někdy používali STM32CubeIDE, Keil nebo jiné ST nástroje, ST-Link ovladač už pravděpodobně máte.
- Windows: pokud desku aplikace nenajde, doinstalujte STSW-LINK009 ze stránek ST.
- Linux: pro přístup bez sudo musí být nastavená udev pravidla pro ST-Link.

### Přehled desek v tomto buildu

V aplikaci a jejích konfiguračních podkladech jsou aktuálně připravené minimálně tyto varianty desek:

- Nucleo-C562RE,
- Nucleo-F303RE,
- Nucleo-F446RE,
- Nucleo-G474RE,
- Nucleo-L476RG.

To ještě automaticky neznamená, že každá z těchto desek bude mít ve všech sestaveních stejné moduly nebo stejné limity. O tom vždy rozhoduje až skutečně nahraný firmware a konfigurace, kterou zařízení po připojení předá aplikaci.

## 3. Instalace a první spuštění

### Windows

1. Stáhněte aktuální instalátor aplikace.
2. Dokončete instalaci standardním průvodcem.
3. Připojte Nucleo desku přes USB.
4. Spusťte Sniffy.

### Linux

1. Nainstalujte distribuční balíček aplikace.
2. Zajistěte, že má váš uživatel přístup k USB debug zařízením (doporučené jednorázové nastavení):

  ```bash
  sudo usermod -aG plugdev $USER
  ```

  Poté se odhlaste a znovu přihlaste.

3. Ověřte přístup k ST-Link bez sudo.

  ```bash
  st-info --probe
  ```

  Pokud `st-info` chybí, doinstalujte jej:

  ```bash
  sudo apt install stlink-tools
  ```

  Pokud se deska stále nezobrazuje, po přihlášení ji odpojte a znovu připojte.
4. Připojte desku a spusťte Sniffy.

### Co se stane po startu aplikace

- aplikace inicializuje témata a hlavní okno,
- po spuštění začne vyhledávat dostupná zařízení,
- pokud je k dispozici pouze jedno vhodné zařízení, může se k němu připojit automaticky,
- zobrazí levý panel modulů,
- připraví dialog přihlášení a nastavení,
- založí DeviceMediator, který obstarává sken zařízení, otevření komunikace a načtení modulů,
- podle dostupných desek nabídne připojení,
- při připojení může nabídnout obnovení poslední session pro konkrétní zařízení.

Ruční vyhledávání lze kdykoli spustit tlačítkem Scan v modulu Device.

![První spuštění aplikace s modulem Device, dostupnými zařízeními a tlačítky Connect a Scan](assets/images/fresh_connect_view.png)

## 4. Orientace v hlavním okně

Hlavní okno je rozdělené na dvě hlavní oblasti.

### Levý panel

- obsahuje tlačítka jednotlivých modulů,
- lze přepínat mezi širokým a úzkým režimem,
- dole zobrazuje verzi aplikace,
- obsahuje stav přihlášení,
- obsahuje patičku s tlačítky pro zúžení menu a otevření nastavení.

### Pravá pracovní oblast

- zobrazuje jednotlivé moduly v dock widgetech,
- po otevření modulu se v ní zobrazí jeho konkrétní UI,
- rozvržení lze přesouvat a ukládat do session,
- při změnách nebo chybách se zde mohou objevit popup hlášky.

### Důležité chování UI

- moduly se nenačítají napevno, ale podle schopností zařízení,
- některé moduly mohou být kvůli konfliktu pinů blokované,
- po flashování firmware nebo změně přihlášení může aplikace zařízení sama znovu otevřít,
- po změně tématu se může zobrazit upozornění, že je vhodný restart aplikace.

### Seznam modulů a jejich stavy

Každý firmware Sniffy nabízí několik funkcí podobných běžným laboratorním přístrojům. V aplikaci jsou tyto funkce reprezentované jako moduly. Seznam dostupných modulů se zobrazí po úspěšném připojení a může se lišit podle desky, MCU a nahraného firmware.

Kliknutím na položku v levém seznamu modul otevřete nebo přepnete jeho stav. Typicky se můžete setkat s těmito stavy:

- OFF (prázdné - bez ikony): modul je zastavený a není aktivní; kliknutím jej otevřete a spustíte.
- ON ![](../graphics/common/status_play.png){.manual-icon-inline}: modul je aktivní, běží a jeho okno je zobrazeno.
- ON HIDN ![](../graphics/common/status_play_hidden.png){.manual-icon-inline}: modul je aktivní a běží, ale jeho okno je skryté.
- IDLE ![](../graphics/common/status_pause.png){.manual-icon-inline}: modul je aktivní, ale momentálně nic nevykonává.
- IDLE HIDN ![](../graphics/common/status_pause_hidden.png){.manual-icon-inline}: modul je aktivní, ale momentálně nic nevykonává a jeho okno je skryté.
- LOCK ![](../graphics/common/status_locked.png){.manual-icon-inline}: modul nelze otevřít, protože potřebné prostředky používá jiný modul.
- PEND (animovaný kroužek): čekání na událost: modul čeká na dokončení nebo potvrzení nějaké akce.

Stav LOCK se typicky týká sdílených prostředků, například časovačů, ADC nebo sdílené paměti.

![Levé menu s dostupnými moduly a jejich aktuálními stavy](assets/images/modules_list_menu.png){.manual-image--panel .manual-scale--85}

### Okna modulů

Každý modul se otevírá v novém dokovatelném okně. Rozvržení si tak můžete upravit uvnitř hlavního okna, nebo si jednotlivé moduly odpojit jako samostatná okna. Dokování a oddokování funguje stejně jako u běžných desktopových aplikací ve Windows, včetně ovládání přes pravou horní část záhlaví okna.
Pravé kliknutí na záhlaví modulu neotevírá nabídku. Moduly otevírejte z levého panelu.

![Rozvržení s více dokovanými okny modulů uvnitř hlavního okna](assets/images/dock_windows.png)

![Stejné rozvržení s oddokovanými okny modulů](assets/images/undock_windows.png)

### Ovládací prvky a zadávání hodnot

GUI používá malou sadu sjednocených ovládacích prvků, které se opakují napříč moduly. Tlačítka, záložky a běžné přepínače jsou záměrně navržené jednoduše, proto stojí za popis hlavně specifičtější vstupní prvky.

<div class="manual-image-stack">
  <table class="manual-image-grid">
    <tr>
      <td><img class="manual-scale--75 manual-image manual-image--standard" src="assets/images/combo_control_return.png" alt="Výběrový ovladač pro změnu hodnoty" /></td>
      <td><img class="manual-scale--75 manual-image manual-image--standard" src="assets/images/combo_control.png" alt="Výběrový ovladač pro změnu hodnoty" /></td>
    </tr>
  </table>
</div>

#### Textový nebo číselný vstup

V některých polích lze zapisovat text nebo čísla přímo. Desetinné hodnoty přijímají lokální oddělovač i tečku, takže české i anglické zadání funguje stejně. Čísla lze zapisovat i se zkrácenými násobnými jednotkami, například 9.9k, 9k9 a 9900 mohou představovat stejnou platnou hodnotu.

![Textový vstup s přímým zadáním hodnot a jednotek](assets/images/textbox_entry_units.png){.manual-scale--60}

#### Ciferníkový vstup

Ciferníkový vstup je jedním z nejpoužívanějších ovladačů ve Sniffy. Existují dvě základní varianty: jedna pracuje s pevnými možnostmi a druhá dovoluje nastavit libovolnou číselnou hodnotu.

- tlačítka: zvyšují nebo snižují hodnotu,
- výběr: přepíná základní jednotku nebo volí hodnotu z předdefinovaných možností,
- textová hodnota: u číselného ciferníku ji lze přepsat přímo,
- ciferník: lze jej ovládat kolečkem myši pro rychlé jemné změny nebo tažením myši pro větší skoky.

Při tažení myší se změna hodnoty odvíjí od směru a vzdálenosti od diagonální osy, takže jde o rychlý způsob, jak se dostat na hrubý rozsah a pak hodnotu doladit.

![Ciferníkový ovladač s interakcí myší](assets/images/rotary_knob_control.png){.manual-scale--50}

#### Společné ovládání grafů

Některé moduly používají společný interaktivní graf, takže se stejné drobné ovladače opakují například v Oscilloscope, FFT pohledu, Sync PWM nebo v generátorech.

- v pravém horním rohu grafu je malé kolečko pro nastavení výraznosti mřížky; každým kliknutím se opacity gridu zvýší o další krok a po dosažení 100 % se dalším kliknutím vrátí na 0 %, takže mřížku lze úplně skrýt nebo naopak zobrazit co nejvýrazněji,
- v pravém dolním rohu grafu je ovladač tloušťky datových křivek; klikáním se cyklicky přepínají tři šířky data series: úzká, středně široká a široká.

## 5. Připojení zařízení

### Postup připojení

1. Připojte desku přes USB.
2. Otevřete modul Device.
3. Stiskněte Scan, pokud se deska neobjeví automaticky.
4. V seznamu vyberte nalezené zařízení.
5. Stiskněte Connect.

### Co aplikace dělá po připojení

- otevře komunikaci s deskou,
- provede reset zařízení do známého stavu,
- načte MCU ID desky a ověří kompatibilitu protokolu firmware,
- vybere platný token a poté pošle do zařízení identitu uživatele a token,
- čeká na potvrzení tokenu nebo demo režimu,
- načte konfiguraci zařízení a připravené moduly,
- případně nabídne obnovu poslední session pro danou desku.

Platný uložený token Full (`FU`) nebo Extended (`EX`) se odešle okamžitě, i bez internetu; obnova
pro tuto desku probíhá na pozadí. Nadále fungují i platné tokeny ze starších verzí bez uloženého typu
licence. Pokud má přihlášený účet pouze demo token, token s prošlou platností nebo žádný token,
aplikace počká nejvýše **2 sekundy** na obnovu s MCU ID desky. Rychlá odpověď s placenou licencí se
použije už při prvním handshaku, bez demo připojení a dalšího resetu. Jinak začne nastavení demo
režimu a stejný požadavek pokračuje na pozadí. Tento limit nezahrnuje detekci desky ani potvrzení
tokenu firmwarem. Odhlášený uživatel se připojí rovnou v demo režimu, bez automatické obnovy
a bez výzvy k přihlášení v prohlížeči.

Pokud obnova dorazí až po odeslání tokenu, nejprve se dokončí aktuální handshake. Změna typu licence
(včetně přechodu Full/Extended nebo přechodu do demo režimu) se použije jedním opětovným otevřením
desky; beze změny licence není další otevření potřeba. Odmítnutí serverem, například kvůli limitu
registrovaných zařízení, se zobrazí jako chyba, nikoli jako vydání demo tokenu. Výjimkou je změna
účtu: deska se znovu otevře, aby přijala novou identitu uživatele.

### Demo režim

Pokud firmware vrátí potvrzení v demo režimu, aplikace zobrazí hlášku Running in demo mode. To je důležité hlavně v situacích, kdy:

- zařízení nemá platné licenční ověření,
- token nebyl přijat,
- některé funkce mají být omezené nebo neaktivní.

### Demo firmware (bez účtu)

Bezplatné **demo firmware** může nahrát kdokoli bez přihlášení: **Settings → Firmware → Free demo firmware (no login) → Flash Demo**.
Je to samostatný build obsahující jen osciloskop (1 MSPS, 10k vzorků) a generátor signálu (100 kS/s, 1k vzorků); na Nucleo-F401RE
je dostupný jen osciloskop. Ostatní moduly odpovídají jako „nepodporováno“, stejně jako na desce, která je neobsahuje.

Aplikace demo firmware pozná automaticky (deska hlásí `FLAV:DEMO`), zobrazí „Demo firmware connected“ a **neodesílá** token,
neregistruje desku na serveru, nečeká na obnovení tokenu ani znovu neotevírá spojení.
Po dobu připojení desky se v **Device → System Info** pod verzí FW zobrazuje **Demo firmware**.
Pozdější přihlášení na tom nic nemění;
pro odemčení všech přístrojů nahrajte licencované firmware (**Install / Flash**) po přihlášení.
Webová aplikace nabízí totéž: pokud přihlášení na webu selže, zvolte na úvodní obrazovce **Continue in demo**.

Stažení demo firmware se na serveru eviduje jen jako anonymní počítadlo (bez účtu a bez IP adresy).

### Modul Device

Modul Device je první a klíčový modul. Zobrazuje:

- seznam dostupných zařízení,
- tlačítka Connect a Scan,
- informace o zařízení, firmware a protokolu,
- mapování pinů pro aktivní moduly,
- grafiku desky a její pinout,
- tlačítko ve spodní části panelu, které otevře **Settings → Firmware** a spustí instalaci podle stavu přihlášení (viz kapitola 8).

### Přepínání obrázku desky a pinoutu

V modulu Device lze pravým kliknutím na obrázek desky přepnout z běžného pohledu do pinoutu. Stejným pravým kliknutím v pinoutu se vrátíte zpět na obrázek desky. Pokud má aplikace k dispozici vektorový pinout, zobrazí ho přímo s aktivními funkcemi pinů podle zapnutých modulů.

Ve vektorovém pinoutu lze pohled přiblížit nebo oddálit kolečkem myši. Podržením levého tlačítka myši a tažením se pinout posouvá. Dvojklik obnoví výchozí oddálený pohled, ve kterém je pinout přizpůsobený velikosti panelu.

To je praktické hlavně při ověřování konfliktů mezi moduly a při zapojování sond, generátorů nebo digitálních linek.

### Jak poznat, že je zařízení opravdu připravené k práci

Za běžného stavu platí, že je zařízení připravené k práci, když:

- v modulu Device vidíte konkrétní název desky místo prázdného nebo skenovacího stavu,
- seznam modulů odpovídá připojenému hardware,
- Device zobrazuje specifikace a pinout místo výchozího obrázku bez zařízení,
- aplikace po připojení nehází opakovaně chybová hlášení,
- u chráněných workflow máte platný login, nebo aspoň vědomě pracujete v demo mode.

### Jak číst názvy pinů v aplikaci

Názvy pinů, které vidíte v modulu Device a v popisech jednotlivých modulů, se nenačítají natvrdo z textu manuálu, ale přicházejí z konfigurace a specifikace zařízení.

Prakticky to znamená:

- stejný modul může mít na různých deskách jiné piny,
- počet kanálů se může lišit podle desky,
- pin označený pomlčkou nebo chybějící položkou obvykle znamená, že daný výstup nebo vstup pro aktuální kombinaci není dostupný,
- nejbezpečnější je vždy řídit se tím, co ukazuje aktuální pinout v modulu Device, ne starším screenshotem z jiné desky.

![Modul Device po připojení s pinoutem a routováním aktivních funkcí](assets/images/pinout_routing.png)

## 6. Přihlášení a licence

Přihlášení řeší samostatný login dialog a serverová autentizace na sniffy.cz. Desktopová aplikace nepracuje s heslem přímo; místo toho spouští přihlášení v prohlížeči.

### Jak login funguje z pohledu uživatele

1. Klikněte na stav přihlášení vlevo dole.
2. Zadejte e-mail.
3. Klikněte na Check Login.
4. Pokud ještě nejste ověření, aplikace otevře výchozí prohlížeč a přesměruje vás na přihlášení na sniffy.cz.
5. Po úspěšném přihlášení aplikace sama průběžně kontroluje stav a uloží token.

### Co dialog zobrazuje

- textové pole pro e-mail,
- odkaz pro registraci na sniffy.cz,
- stavovou zprávu,
- tlačítko Check Login,
- tlačítko Close,
- při platném loginu také tlačítko Logout.

### Platnost tokenu

- token je vydaný na 1 týden,
- aplikace ukládá jeho platnost lokálně,
- po vypršení platnosti je pro nahrání licencovaného firmwaru nutné nové přihlášení. **Flash Demo** zůstává dostupné.

Výpadek sítě neprodlužuje uloženou platnost a placené tokeny s prošlou platností se do desky
neodesílají. Přihlášení bez desky ke stejnému účtu nenahradí ani neprodlouží dosud platný placený
token pro použití desky. Tokeny zůstávají společné pro účet; u každého nově připojeného MCU se
přesto ověřuje registrace. Uložený typ licence určuje pouze načasování připojení; oprávnění nadále
ověřuje firmware.

### Kdy je login důležitý

- při stahování licencovaného firmwaru ze serveru,
- při obnovování session navázaných na licencované zařízení,
- při handshaku mezi aplikací a firmware, pokud zařízení vyžaduje ověření.

![Login dialog pro neznámého nebo dosud neověřeného uživatele](assets/images/login_unknown_user.png){.manual-scale--80}

![Login dialog pro již přihlášeného uživatele s uloženým tokenem](assets/images/login_logged_in.png){.manual-scale--80}

## 7. Nastavení aplikace

Dialog nastavení má čtyři stránky: General, Appearance, Firmware a About.

### 7.1 General

V sekci General najdete správu session.

#### Restore session after startup

Možnosti jsou tři:

- No: session se po připojení automaticky neobnovuje,
- Always ask: aplikace se zeptá, zda obnovit poslední session pro konkrétní zařízení,
- Yes: session se obnovuje automaticky.

#### Smart session layout and geometry

Možnosti:

- Off: při načtení session se obnoví i uložená pozice a rozměry okna,
- On: aplikace se pokusí zachovat aktuální umístění okna a použít jen vhodnou velikost a rozvržení.

#### Session

Tlačítka:

- Save: uloží aktuální session do JSON souboru,
- Load: načte dříve uloženou JSON session.

### 7.2 Appearance

Sekce Appearance umožňuje výběr motivu aplikace. V aktuálním kódu jsou připravené tyto motivy:

- Dark,
- Light,
- Dawn,
- Greenfield,
- MS-DOS,
- Ember,
- Sniffy Dark (tmavý motiv v barvách webu sniffylab.com),
- Sniffy Light (světlý motiv v barvách webu sniffylab.com).

Desktopová aplikace startuje s motivem Dawn, verze v prohlížeči s motivem Sniffy Dark.

Po změně tématu může aplikace upozornit, že je vhodný restart, aby se nový vzhled projevil konzistentně.

### 7.3 Firmware

Sekce Firmware obsahuje:

- tlačítko **Install / Flash** pro licencovaný firmware (bez přihlášení je neaktivní),
- tlačítko **Flash Demo** pro demo firmware, dostupné i bez přihlášení,
- progress bar,
- log průběhu operace,
- tlačítko Mass Erase.

Volba zdroje firmware je v interní implementaci přítomná, ale v aktuálním UI je skrytá. Z pohledu uživatele tedy firmware update funguje jako jedna inteligentní akce: aplikace sama rozhodne, zda použije kompatibilní lokální cache, nebo stáhne nový firmware.

### 7.4 About

Sekce About obsahuje:

- verzi aplikace,
- odkaz na přehled open-source notices,
- tlačítko Third-party licenses.

![Dialog Settings na stránce General se správou session](assets/images/settings_dialog_general.png){.manual-scale--80}

![Dialog Settings na stránce Appearance se seznamem témat](assets/images/settings_dialog_appearance.png){.manual-scale--80}

## 8. Aktualizace firmware

Firmware update je navržený tak, aby byl pro uživatele co nejjednodušší, ale zároveň bezpečný vůči nekompatibilním verzím.

### Typický postup

1. Pro licencovaný firmware se přihlaste. Pro demo firmware tento krok přeskočte.
2. Otevřete Settings.
3. Přejděte na Firmware.
4. Klikněte na **Install / Flash** nebo **Flash Demo**.
5. Sledujte progress bar a log.
6. Po dokončení nechte aplikaci zařízení znovu otevřít nebo desku znovu připojte.

Tlačítko v panelu Device provede kroky 2–4 jedním kliknutím:

- Po přihlášení **Find device and flash / update firmware** spustí **Install / Flash**.
- Bez přihlášení **Find device and flash demo firmware** spustí **Flash Demo** a nahradí stávající firmware na desce demo verzí.

### Co aplikace kontroluje na pozadí

- připojení ke ST-Link,
- MCU UID a typ MCU,
- dostupnost manifestu nejnovějšího firmware,
- kompatibilitu firmware s verzí desktop aplikace,
- kompatibilitu protokolu,
- platnost přihlášení u licencovaného firmwaru,
- dostupnost lokálně cachované kompatibilní binárky.

### Důležité vlastnosti

- licencovaný firmware se ukládá do cache pro konkrétní MCU UID, na které je vázaný,
- demo firmware se ukládá do cache podle typu MCU,
- kompatibilní lokální cache může být použita místo nového stahování,
- nekompatibilní nebo chybějící metadata firmware aplikace odmítne.

### Mass Erase

Mass Erase:

- smaže firmware z zařízení,
- používá ST-Link mimo běžnou komunikační cestu,
- po dokončení zařízení odpojí z běžné aplikace,
- je vhodné používat jen tehdy, když opravdu potřebujete čistý stav.

> Pozor: Mass Erase je destruktivní operace. Po jejím dokončení nebude na desce funkční Sniffy firmware, dokud ho znovu nenahrajete.

![Dialog Settings na stránce Firmware s flashováním a logem průběhu](assets/images/settings_dialog_flash.png){.manual-scale--80}

## 9. Přehled modulů

| Modul | Účel | Typické použití |
| --- | --- | --- |
| Device | informace o desce a pinoutu | výběr zařízení, kontrola pinů |
| Oscilloscope | akvizice analogových signálů | měření průběhu, trigger, FFT |
| Counter | přesné měření frekvence a časů | HF, LF, ratio, intervaly |
| Voltmeter | měření napětí | sledování DC/AC hodnot, logování |
| Sync PWM | synchronní PWM výstupy | řízení motorů, časově svázané PWM |
| Arb. generator | analogové průběhy | sinus, pila, obdélník, vlastní data |
| PWM generator | PWM generování přes variantu generátoru | PWM s doplňkovými parametry |
| Pattern gen. | digitální patterny a protokoly | UART, SPI, I2C, kódování |
| Voltage source | DC napěťové výstupy | reference, bias, testování |
| Bus | řízení nebo pasivní sledování I2C a SPI | vyhledání zařízení, přenos a záznam dat (G474RE, EX) |

### Ne každá deska nabízí stejné moduly a limity

Přehled modulů výše je záměrně obecný. V praxi se mezi deskami liší zejména:

- počet dostupných kanálů,
- konkrétní piny přiřazené jednotlivým funkcím,
- maximální frekvence,
- velikost paměti pro akvizici nebo generování,
- dostupnost speciálních režimů.

Proto má smysl před první prací s novou deskou vždy otevřít modul Device a projít si:

- počet kanálů,
- seznam pinů,
- maximální hodnoty,
- případné omezení nebo konflikty mezi moduly.

## 10. Modul Oscilloscope

Oscilloscope je nejbohatší modul v aplikaci. Je rozdělený do pěti záložek: Set, Meas, Cursors, Math a Adv.

### 10.1 Záložka Set

V záložce Set nastavíte:

- časovou základnu,
- pretrigger,
- aktivní kanály CH1 až CH4 (a na deskách, které to podporují, navíc kanály CH5 až CH8),
- trigger mode: Auto, Normal, Single, Stop,
- trigger edge: rising nebo falling,
- trigger channel,
- trigger level,
- memory policy,
- vertikální měřítko a posun pro vybraný kanál,
- práci s matematickým kanálem.

### 10.2 Záložka Meas

Záložka Meas přidává měření nad daty. K dispozici jsou alespoň tyto veličiny:

- RMS,
- RMS-AC,
- Mean,
- Min,
- Max,
- Peak-to-peak,
- Frequency,
- Period,
- Duty,
- High,
- Low,
- Phase,
- Clear all.

Peak-to-peak je rozdíl mezi nejvyšším a nejnižším vzorkem záznamu, i když je
celý průběh pod nulou. Frekvence, perioda a střída zobrazí **N/A**, pokud
v záznamu není rozpoznán úplný cyklus.

### 10.3 Záložka Cursors

Umožňuje pracovat s kurzory v časové a amplitudové oblasti. K dispozici jsou:

- horizontální kurzory A a B,
- vertikální kurzory A a B,
- kurzory i pro FFT pohled,
- volba typu kurzorů a přiřazeného kanálu.

Po zapnutí kurzorů lze obě čáry přetahovat přímo v grafu levým tlačítkem myši.
Ovládací prvky a naměřené hodnoty se průběžně aktualizují. Časové/frekvenční
kurzory se pohybují doleva a doprava, amplitudové nahoru a dolů. Přetahování
funguje i v FFT a XY pohledu a respektuje napěťové měřítko a posun kanálu.
Tažení mimo čáry kurzorů nadále posouvá graf; zoom kolečkem zůstává beze změny.

### 10.4 Záložka Math

Math umožňuje dva typy práce:

- symbolický výpočet nad kanály,
- FFT.

Ve FFT části lze nastavovat:

- vstupní kanál,
- typ okna,
- způsob zobrazení,
- délku FFT,
- vertikální škálování.

### 10.5 Záložka Adv

V Advanced části je možné nastavovat:

- rozlišení,
- vlastní sampling frequency,
- vlastní data length,
- pracovní režim včetně XY zobrazení,
- volbu os X a Y v XY módu.

#### Vlastní napěťový rozsah

V sekci **Voltage range** zadejte **Vmin** a **Vmax** ve voltech (s krokem 1 mV)
a zvolte **Custom**. Změny v režimu Custom potvrďte Enterem nebo opuštěním pole.
Od další akvizice bude nejnižší kód ADC odpovídat Vmin
a nejvyšší Vmax na všech kanálech. Přepočtené hodnoty používá graf, měření,
matematika, FFT i kurzory. Dříve uložené akvizice si ponechají původní rozsah.
Volba **Firmware** vrátí použití rozsahu odesílaného deskou.
Svislý **Shift** v záložce Set má meze −1× až +2× šířka rozsahu (`Vmax − Vmin`).
Při zúžení rozsahu se případný posun mimo nové meze omezí na nejbližší mez.
Aktivace vlastního rozsahu se neukládá a nemění fyzický rozsah ani povolené napětí na vstupu ADC.

#### Historie akvizic a průměrování signálu

Záložka **Adv** uchovává v paměti aplikace posledních **128 úplných surových akvizic**.
Tlačítka **Previous**, **Next** a posuvník historie (nejstarší záznam vlevo) umožňují
procházet jednotlivé záznamy. Procházení pozastaví akvizici a zobrazí surový signál
s původní vzorkovací frekvencí a časovou základnou. Měření, math, kurzory a FFT pracují
se zobrazeným záznamem. **Live** vrátí nejnovější záznam a obnoví aktuální režim triggeru;
v režimu Single spustí jednu novou akvizici. Data na cestě po pozastavení výběr nepřepíšou.

Přepínač **Averaging: On** zapne průměrování; posuvníkem vyberte **2-128 akvizic**.
Vybraný počet se zobrazuje nad posuvníkem. Průměrují se odpovídající vzorky posledních akvizic
pro potlačení náhodného šumu. V režimu Live používají graf, měření, math a FFT tento
aritmetický průměr. Indikátor Average ukazuje skutečný a požadovaný počet akvizic.
Historie vždy uchovává a zobrazuje surová data. Použijte stabilní trigger a opakující
se signál; průměrování nesrovnaných nebo proměnných signálů může rozmazat hrany
a skrýt ojedinělé události.

Průměrování se resetuje při změně vzorkovací frekvence, délky paměti, rozlišení,
počtu kanálů, pretriggeru, nastavení triggeru nebo geometrie přijatých dat.
Historie zůstává dostupná, ale staré záznamy nevstupují do nového průměru.
Historie ani průměrování se neukládají s layoutem. Velké záznamy zvyšují spotřebu
paměti; po dosažení limitu se nejstarší záznam zahodí.

### Typický pracovní postup

1. Otevřete Oscilloscope.
2. Zapněte požadované kanály.
3. Nastavte time base a trigger.
4. Sledujte průběh na grafu.
5. Přidejte měření nebo FFT podle potřeby.

### Na co si dát pozor

- ne všechny kombinace kanálů a délek paměti jsou vhodné pro FFT,
- chybný matematický výraz vede k neplatnému math trace,
- XY mód dává smysl jen se dvěma validními kanály,
- rozsah a rychlost akvizice závisí na hardware.

![Oscilloscope v běžném režimu s aktivními kanály a záložkou Set](assets/images/scope_welcome_view.png)

![Oscilloscope v pokročilém použití s rozšířenými matematickými funkcemi](assets/images/scope_math_extension.png)

## 11. Modul Counter

Counter je rozdělený do čtyř měřicích režimů: HF, LF, Ratio a Intervals.

### HF

Použijte pro vysokofrekvenční měření. Typicky nastavujete:

- měřenou veličinu Frequency nebo Period,
- averaging nebo chování chybového zobrazení,
- gate time.

### LF

Použijte pro pomalejší signály. K dispozici bývá:

- volba kanálu,
- Frequency nebo Period,
- počet vzorků,
- volba multiplier,
- zobrazení duty cycle.

### Ratio

Vhodné pro poměr dvou frekvencí nebo souvisejících vstupů. Důležitý je hlavně počet vzorků a stabilita referenčního vstupu.

### Intervals

Použijte pro měření času mezi dvěma událostmi. Nastavujete:

- pořadí událostí,
- hrany A a B,
- timeout.

### Typický pracovní postup

1. Otevřete Counter.
2. Vyberte režim.
3. Nastavte kanál nebo parametry měření.
4. Spusťte měření.
5. Sledujte hlavní hodnotu i historii.

### Poznámky

- dostupné maxima závisejí na boardu,
- intervalové měření má timeout až do hodinových hodnot,
- při špatné kvalitě signálu nebo nevhodném vstupu mohou být výsledky nestabilní.

![Modul Counter v HF režimu s hlavní hodnotou, historií a ovládacími prvky](assets/images/counter_hf_mode.png){.manual-scale--95}

## 12. Modul Voltmeter

Voltmeter je postavený na stejné akviziční základně jako osciloskop, a proto s ním sdílí prostředky. Výchozí vzorkovací frekvence ADC je 5 ksps a délka měření odpovídá dvěma periodám sítě 50 Hz (200 vzorků, 40 ms). Zobrazená hodnota odpovídá průměru měřeného signálu.

- Je možné zobrazit min/max naměřené hodnoty nebo zvlnění napětí a jeho frekvenci.
- Vdd se vzorkuje jednou za N vzorků, aby bylo možné měření průběžně kalibrovat.
- S vyšším počtem vzorků pro průměrování se Vdd vzorkuje po delší dobu a výsledná přesnost bývá lepší.
- Průběžné vzorkování Vdd lze přeskočit zapnutím rychlého režimu Fast. Úvodní kalibrace Vdd proběhne vždy, i v režimu Multimode.

Voltmeter má tři záložky: Control, Data log a Adv.

### Control

V Control části můžete:

- zapnout nebo vypnout jednotlivé kanály,
- zvolit Normal nebo Multimode pro postupné měření více vstupů každého ADC kanálu,
- přepnout Speed mezi Normal a Fast,
- nastavit averaging od 1 do 64 vzorků,
- zvolit způsob zobrazení doplňkových údajů: Min/Max, Ripple nebo None,
- sledovat aktuální Vcc,
- sledovat průběžný progress.

Zapnutí kanálů Normal a výběr vstupů Multimode se pamatují nezávisle při přepínání režimu i opětovném otevření modulu a ukládají se do session.

Zobrazení Consolidated má vlevo od popisků kanálů dvě malé ikony. Ikona historie otevře **History samples** pro nastavení
100 až 1000 vzorků. **Clear history** vymaže všechny společné průběhy a vynuluje osu vzorků,
ale zachová aktuální hodnoty i historii oddělených displejů. Délka historie se ukládá do
rozložení session. Ovládání funguje také v Multimode.

### Adv

- Síťová frekvence: **50 Hz** (výchozí) nebo **60 Hz**.
- Délka měření: **1, 2, 4 nebo 8 period**, výchozí jsou **2**.
- Vzorkování ADC: **Coarse (5 kHz)** nebo **Fine (50 kHz)**, výchozí je Slow.

Počty period, které překračují paměť připojené desky, se automaticky znepřístupní podle aktivních kanálů a nastavení vzorkování. Pokud se aktuální počet period již nevejde, sníží se na nejvyšší dostupnou možnost.

Počet vzorků je vzorkovací frekvence krát počet period děleno síťovou frekvencí, zaokrouhlený na nejbližší vzorek. Měření přes přibližně celé periody potlačuje síťové rušení. Nastavení platí pro Normal i Multimode, použije se při příští konfiguraci měření a ukládá se do session. Nezávisí na volbě Speed v Control, která řídí průběžnou kalibraci Vdd. Kalibrace reference používá vlastní vzorkování 5 kHz.

### Data log

V Data log části můžete:

- vybrat soubor pro záznam,
- vidět cestu k vybranému souboru,
- spustit a zastavit logování.

Záznam probíhá do standardního CSV souboru. Datalog obsahuje datum a čas pořízení vzorku, odpovídající Vdd a naměřené hodnoty jednotlivých kanálů.

### Co se ukládá

Log obsahuje na každém řádku alespoň:

- index vzorku,
- datum,
- čas s milisekundami,
- aktuální Vdd,
- hodnoty jednotlivých kanálů.

### Typický pracovní postup

1. Otevřete Voltmeter.
2. Zapněte potřebné kanály.
3. Nastavte averaging a režim zobrazení.
4. Pro logování přejděte do Data log.
5. Vyberte soubor a spusťte Start.

### Poznámky

- bez vybraného souboru logování nespustíte,
- při novém startu logování se soubor přepisuje,
- kvalita měření závisí na stabilitě reference a zapojení.

![Voltmeter s vícekanálovým měřením a zobrazením Vcc](assets/images/voltmeter_view.png){.manual-scale--80}

![Voltmeter během aktivního logování dat](assets/images/voltmeter_active_logging.png){.manual-scale--80}

<div class="manual-table-half" markdown="1">

| sample ID | date       | time         | Vdd   | Voltage CH1 | Voltage CH2 | Voltage CH3 | Voltage CH4 |
| --------- | ---------- | ------------ | ----- | ----------- | ----------- | ----------- | ----------- |
| 0         | 01.04.2021 | 11:39:59.611 | 3.323 | 0.0682914   | 0.0686606   | 0.209109    | 1.4729      |
| 1         | 01.04.2021 | 11:40:00.736 | 3.323 | 0.0718227   | 0.0728447   | 0.222619    | 1.57114     |
| 2         | 01.04.2021 | 11:40:01.541 | 3.323 | 0.0695935   | 0.06956     | 0.221218    | 1.57103     |
| 3         | 01.04.2021 | 11:40:01.874 | 3.324 | 0.0687527   | 0.0712899   | 0.223016    | 1.57208     |

<div class="manual-caption">Ukázka výsledného CSV datalogu z modulu Voltmeter</div>
</div>

## 13. Modul Sync PWM

Sync PWM slouží pro synchronní PWM výstupy na více kanálech.

### Hlavní funkce

- frekvence pro jednotlivé kanály,
- duty cycle,
- fáze,
- zapínání a vypínání kanálů,
- náhled průběhu v grafu,
- equidistant rozložení fází,
- podle varianty hardware také invertování nebo závislé kanály.

### Kdy se hodí

- synchronní vícekanálové PWM,
- časově svázané řídicí signály,
- experimenty s fázovým posunem.

### Na co si dát pozor

- některé desky mohou mít kanály navázané nebo sdílené,
- u závislých kanálů nemusí být všechny ovladače aktivní,
- skutečný rozsah frekvencí a přesnost určuje hardware.

![Modul Sync PWM s více kanály a náhledem průběhů](assets/images/syncpwm_view.png){.manual-scale--85}

## 14. Moduly Arb. generator a PWM generator

V aplikaci jsou dvě příbuzné generátorové varianty.

### Arb. generator

Slouží pro analogové nebo obecné průběhy.

#### Princip generování

Generátor využívá časovače, DMA a DAC k tomu, aby analogový signál generoval přímo hardwarově. Signál je v paměti reprezentován jako pole vzorků a při každém přetečení čítače se další vzorek odešle do DAC.

- Tento přístup nevyžaduje prakticky žádný procesorový čas MCU.
- DDS se zde nepoužívá, protože by spotřebovávalo CPU čas.
- DAC v MCU mají omezené možnosti z hlediska maximální rychlosti generování a výstupního proudu.
- Když se signál blíží napájecímu napětí nebo GND, může být zkreslený, protože výstupní buffer DAC neumí jít zcela k okrajům rozsahu.

#### Hlavní funkce

- tvar průběhu: sinus, pila, obdélník, arbitrary z datového souboru,
- frequency,
- amplitude,
- offset,
- phase,
- duty cycle pro obdélník,
- počet aktivních kanálů,
- memory modes: Best fit, Long, Custom,
- software sweep,
- synchronizace kanálů vůči CH1,
- načtení vlastního waveform souboru,
- progress během generování.

#### Graf signálu

Graf ukazuje, jak budou průběhy vypadat při generování přes DAC. Standardně se zobrazuje jedna perioda signálu, což je užitečné hlavně při porovnání tvaru, offsetu a amplitudy.

![Arbitrary generator s ovládáním průběhu a hlavním náhledem signálu](assets/images/arbgen_view.png){.manual-scale--85}

![Graf reálného DAC výstupu generátoru](assets/images/arbgen_real_dac_out.png){.manual-scale--85}

#### Délka paměti

Kvůli principu generování nelze při plné délce paměti vždy nastavit frekvenci úplně přesně, protože hodinový signál MCU se dělí celočíselně. Přesnější frekvenci lze často získat právě úpravou délky paměti.

Dostupné režimy jsou:

- Best Fit: délka bufferu se upraví tak, aby chyba nastavené frekvence byla co nejmenší; minimální délka bývá omezená na přibližně čtvrtinu maximálního bufferu,
- Long: použije se nejdelší možná délka paměti pro danou frekvenci,
- Custom: uživatel ručně určí počet vzorků, které se mají generovat.

#### Změna frekvence za běhu

Výstupní frekvenci lze měnit i během generování. V takovém případě se délka paměti uzamkne a mění se hlavně vzorkovací frekvence. Tím pádem je změna frekvence praktická, ale ne vždy zcela přesná.

Maximální frekvence je omezená maximální vzorkovací frekvencí DAC a délkou paměti:

$$
f_{max} = \frac{f_{s,DAC}}{n}
$$

Například při maximální vzorkovací frekvenci DAC 2 MSPS a délce paměti 1000 vzorků vychází maximální frekvence výstupního signálu přibližně 2 kHz.

#### Synchronizace frekvence a fáze

Pokud používáte více kanálů, generátor umí frekvenční synchronizaci s kanálem CH1. Podle nastavení GUI lze zároveň synchronizovat i fázi.

Při změně frekvence nebo při sweepu se může zejména ve vyšších frekvencích stát, že fázová synchronizace mírně ujede. Pokud k tomu dojde, obvykle pomůže synchronizaci příslušného kanálu vypnout a znovu zapnout.

#### Rozmítání frekvence

Záložka **Sweep** vedle záložek kanálů obsahuje svisle uspořádané ovládací prvky. CH1, CH2 a CH3 mají nezávislé zapnutí sweepu, minimální a maximální frekvenci, čas, průběh a režim. Ovládání CH2 a CH3 se zobrazí, pokud je příslušný kanál dostupný a zapnutý. Stejné ovládání je dostupné také v PWM generátoru.

- **Linear** mění frekvenci po stejných přírůstcích; **Exponential** ji mění ve stejném poměru (logaritmické rozložení frekvencí).
- **Saw** zvyšuje frekvenci od minima k maximu, při další aktualizaci skočí zpět na minimum a opakuje se.
- **Up / down** symetricky zvyšuje frekvenci k maximu a snižuje ji zpět bez skoku v bodech obratu.
- **Sweep time (per leg)** určuje čas jednoho směru. Celý cyklus nahoru/dolů trvá dvojnásobek tohoto času.

Volba **Sync with CH1** v sekci CH2 nebo CH3 nastaví CH1 jako hlavní kanál. Jde o stejnou frekvenční synchronizaci jako v záložce kanálu: kanál sleduje frekvenci i sweep CH1 a jeho nezávislé ovládání sweepu je zakázané, ale nastavení se neztratí. Vypnutí synchronizace obnoví nezávislé ovládání.

Sweep je implementovaný softwarově s aktualizací frekvence přibližně každých 50 ms. Synchronizované kanály se stejnou délkou vzorků používají společnou aktualizaci frekvence ve firmwaru, tedy stávající cestu pro zachování fázové synchronizace a nastaveného fázového posunu. Nezávislé sweepy nejsou fázově svázané; skutečná stabilita fáze závisí na hardwaru, zejména při vysokých frekvencích nebo různých délkách souborů s vlastními daty.

Parametry sweepu lze měnit i za běhu, ale stále platí omezení vycházející z maximální frekvence DAC a zvolené délky paměti.

#### Vstup z vlastního souboru

Při volbě typu Arbitrary umí GUI načíst soubory CSV nebo TXT a parser se snaží rozpoznat běžné varianty formátu automaticky.

Rozpoznává zejména:

- první řádek jako data nebo jako hlavičku,
- oddělovače hodnot, například čárku nebo středník,
- desetinnou čárku i desetinnou tečku,
- více kanálů s různou délkou,
- data vyjádřená v napětí nebo jako surové DAC hodnoty,
- časovou osu v prvním sloupci, pokud jsou hodnoty ekvidistantní.

Níže jsou čtyři praktické varianty, které odpovídají ukázkám v přiložených screenshotech i aktuální implementaci loaderu.

#### Příklad 1: časová osa + jeden kanál

<div class="manual-table-half" markdown="1">

| time | data |
| --- | --- |
| 0.01 | 0.2 |
| 0.02 | 0.5 |
| 0.03 | 1 |
| 0.04 | 1.5 |

</div>

Tento formát je vhodný pro jeden analogový kanál. Pokud je první sloupec ekvidistantní, aplikace z něj odvodí sample rate a do samotných dat už ho nezapočítá jako kanál.

#### Příklad 2: časová osa + dva kanály

<div class="manual-table-half" markdown="1">

| time | data | data2 |
| --- | --- | --- |
| 0,01 | 0,2 | 2 |
| 0,02 | 0,5 | 3 |
| 0.03 | 1 | 1 |
| 0.04 | 1.5 |  |
| 0.05 | 1.9 |  |

</div>

Tady jsou vidět dvě důležité vlastnosti parseru: umí kombinaci desetinné čárky i tečky a podporuje víc kanálů v jednom souboru. V praxi mohou mít jednotlivé kanály i různou délku.

#### Příklad 3: jeden sloupec surových DAC hodnot

<div class="manual-table-half" markdown="1">

| DAC |
| --- |
| 512 |
| 1024 |
| 2048 |
| 1536 |
| 1024 |

</div>

Pokud hodnoty výrazně přesahují běžný napěťový rozsah, loader je vyhodnotí jako surové DAC kódy a přepočítá je podle zvoleného rozlišení a výstupního rozsahu.

#### Příklad 4: jeden sloupec napěťových hodnot

<div class="manual-table-half" markdown="1">

| data |
| --- |
| 0,1 |
| 0.8 |
| 1.03 |
| 0.04 |

</div>

Nejjednodušší varianta pro jeden kanál bez hlavičky a bez časové osy. Opět funguje desetinná čárka i tečka, takže se hodí pro ručně psané krátké waveform soubory.

### PWM generator

PWM generator využívá příbuzný základ, ale orientuje se na PWM generování. V praxi může přidat nebo zvýraznit parametry jako PWM frequency a synchronizaci PWM parametrů.

### Typický pracovní postup

1. Otevřete Arb. generator nebo PWM generator.
2. Zvolte tvar signálu.
3. Nastavte frekvenci, amplitudu, offset a případně fázi.
4. U arbitrary módu načtěte vlastní soubor.
5. Spusťte generování a sledujte progress.

### Poznámky

- při běžícím generování nemusí jít měnit všechny parametry,
- vlastní průběh musí respektovat kapacitu bufferu,
- sweep a synchronizace jsou výkonné, ale závislé na konkrétním hardware.

![PWM generator se sweepem a specifickým nastavením PWM parametrů](assets/images/pwmgen_view.png)

## 15. Modul Pattern gen.

Pattern gen. je určený pro digitální patterny a protokolové scénáře. Jde o jeden z nejuniverzálnějších modulů, protože kombinuje běžné logické vzory i komunikační protokoly.

### Hlavní ovládací prvky

- výběr patternu,
- frekvence,
- délka nebo počet kanálů,
- reset patternu,
- generování a průběhový progress,
- přepínač **Live update**,
- speciální nastavení podle zvoleného patternu.

### Live update (změny za běhu)

Přepínač **Live update** je ve výchozím stavu vypnutý. Během generování jsou nastavení zamčená a úpravy mřížky se projeví pouze v náhledu.

Zapnutím **Live update** přenesete aktuální náhled na výstup a můžete nastavení měnit za běhu. Rychlé úpravy se sloučí do jedné aktualizace.

- Při změně samotné frekvence se přeladí vzorkovací časovač bez zastavení generátoru.
- Při změně vzorků nebo režimu pinů I2C se výstup krátce zastaví. Tlačítko ukazuje průběh nahrávání a generování se pak automaticky obnoví.

Vypnutím **Live update** zrušíte čekající aktualizace včetně těch, které čekají na dokončení nahrávání. Již zahájené nahrávání se dokončí. Stav přepínače se ukládá s rozložením session.

### Dostupné patterny

- User Defined,
- Counter Clock,
- Binary Code,
- Gray Code,
- Quadrature,
- PRBS,
- PWM,
- Line Code,
- 4B/5B,
- Johnson N-Phase,
- PDM,
- Parallel Bus,
- UART,
- SPI,
- I2C.

### Patterny a jejich typické parametry

#### User Defined

- ruční editace pattern gridu.

#### Quadrature

- volba sekvence A->B nebo B->A,
- vhodné pro enkodérové scénáře.

#### PRBS

- volba řádu pseudo-náhodné sekvence.

#### Line Code

Podporované typy z kódu zahrnují minimálně:

- NRZ-L,
- RZ,
- Manchester,
- Miller,
- BiPhaseMark,
- BiPhaseSpace.

#### UART

Typické volby:

- baud rate,
- počet datových bitů,
- parity,
- počet stop bitů,
- bit order,
- idle level,
- framing error,
- break.

#### SPI

Typické volby:

- SPI mode,
- word size,
- bit order,
- CS gating,
- pause between transfers.

#### I2C

Typické volby:

- clock frequency,
- address mode 7bit nebo 10bit,
- adresa,
- read/write,
- ACK,
- clock stretching,
- repeated start.

Pattern I2C používá příslušné piny v režimu open-drain, ostatní patterny v režimu push-pull. Za běhu se režim pinů změní až při přenosu nového patternu na výstup.

### Na co si dát pozor

- složitější patterny mohou významně měnit efektivní délku výstupu,
- protokoly UART, SPI a I2C mají své vlastní timing limity,
- dostupný počet linek závisí na desce a firmware.

![Pattern generator s výběrem paternu a panelem nastavení](assets/images/pattgen_pattern_list.png)

## 16. Modul Voltage source

Voltage source slouží k nastavování analogových DC úrovní na dostupných kanálech.

### Hlavní funkce

- nastavení výstupního napětí pro každý kanál,
- zapínání kanálů,
- přehledné zobrazení hodnoty a relativní úrovně,
- zobrazení aktuální reference Vcc.

### Typické použití

- biasování vstupů,
- jednoduchý referenční zdroj,
- testování analogové části obvodu.

### Omezení

- rozsah napětí určuje DAC a napájecí/reference desky,
- záporné napětí nepodporuje,
- výstup je přímo závislý na fyzickém zatížení výstupu.

![Voltage source s více kanály a ovládáním napěťových úrovní](assets/images/voltage_source_view.png){.manual-scale--80}

### 16.1 Frekvenční analýza (Frequency analysis)

Frekvenční analýza postupně mění sinusové buzení a měří přenos testovaného obvodu (DUT) **H = výstup / vstup** pomocí dvou vstupů osciloskopu. Jde o kombinaci osciloskopu a arbitrárního DAC generátoru řízenou z počítače, nikoli o samostatný přístroj ve firmware. Dostupnost i proveditelné nastavení závisí na desce, firmware a omezeních demo režimu: je nutný DAC výstup a nejméně dva ADC vstupy. Zdroje osciloskopu a DAC zůstávají rezervované po celou dobu otevření modulu, i mezi jednotlivými sweepy.

#### Zapojení

- Připojte **DAC CH1** na vstup DUT a **scope CH1** na stejný vstup jako referenci.
- Výstup DUT připojte na **scope CH2** jako odezvu a propojte **společnou zem**.
- V záložce **Connection** vyberte externí ADC pin pro **Reference CH1** a **Response CH2** ze seznamů poskytnutých deskou. Volba **Default** použije výchozí pin daného kanálu z firmware.
- Amplituda je **Vpp (špička–špička)**, nikoli RMS. Sinusový výstup se pohybuje od **offset − Vpp/2** do **offset + Vpp/2**. Celý tento rozsah musí zůstat v mezích DAC a oba měřené signály v mezích ADC. Zohledněte zesílení DUT, stejnosměrnou složku, zatížení a možné ořezání.

#### Nastavení a spuštění sweepu

1. Nastavte počáteční/koncovou frekvenci (kladnou a přísně rostoucí), počáteční/koncovou amplitudu ve Vpp a počet bodů na dekádu.
2. V záložce **Acquisition** zvolte nezávisle **Linear** nebo **Logarithmic** pro rozložení frekvence i amplitudy. Obě frekvenční rozložení používají **ceil(log10(koncová frekvence / počáteční frekvence) × body na dekádu)** intervalů a zahrnují oba krajní body. Přepínač mění rozmístění bodů, nikoli tento počet intervalů.
3. Amplituda se mezi krajními hodnotami interpoluje podle normalizovaného indexu bodu **t = i / počet intervalů**: pro Linear platí **A(t) = Astart + t(Astop − Astart)**, pro Logarithmic **A(t) = Astart × (Astop/Astart)^t**. Obě krajní hodnoty Vpp musí být kladné.
4. Nastavte DC offset, počet průměrování, cílový počet pozorovaných period (**16–512**) a dobu ustálení (**0–10 s**, s milisekundovým rozlišením). Rozsah amplitudy a offsetu odpovídá nahlášeným napěťovým mezím DAC desky (obvykle **0–VCC** pro offset a nejvýše **VCC Vpp** pro amplitudu); celý rozsah offset ± Vpp/2 se stále musí vejít do mezí DAC. Vzorkovací frekvence a délka záznamu se volí automaticky; ovládání vzorků na periodu již není dostupné. V aliasovém režimu jde o periodu pozorovaného aliasu. Dials frekvence, amplitudy, offsetu a ustálení zobrazují tři desetinná místa ve vybrané jednotce a během psaní nepřepisují text. Počet bodů, průměrů a period používá stejné nastavení bez desetinných míst a adaptivní tlačítka +/- jako ovládání počtu vzorků v čítači. Doba ustálení používá sekundy s běžnými předponami **ms/s**, nikoli „kms“.
5. Použijte zvýrazněné ovládání spuštění, zastavení/zrušení a exportu pod záložkami ve stejném ovládacím panelu. Před spuštěním se ověří nastavení generátoru, akvizice a konflikty vybraných pinů. Rozsah zadávání frekvence v UI není údajem o šířce pásma desky. Zastavení ponechá dosavadní výsledky.

V každém bodě se použije hledání délky periody a děliče v režimu **Best fit** arbitrárního generátoru a nahraje se nová perioda odvozená ze sinusovky. Jsou vyžadovány nejméně **dva vzorky DAC na periodu**, takže digitální mez generování odpovídá polovině nahlášeného limitu vzorkování DAC (navíc platí 24bitový limit přenosu vzorkovací frekvence). Dvouvzorkové periody používají fázový posun **90 stupňů**, aby vznikly hodnoty offset + Vpp/2 a offset - Vpp/2 místo konstantního offsetu. Třívzorkové periody používají **15 stupňů**; čtyři a více vzorků zachovává nulovou fázi. Vpp udává jmenovitou amplitudu sinusovky: řídké vzorkování a analogová odezva DAC mohou snížit skutečné rozpětí výstupu a přidat harmonické. Analogová věrnost a aliasované harmonické mohou omezit použitelnou frekvenci pod digitální mez. Vzorkování i ustálení vycházejí ze skutečné frekvence vrácené generátorem. Výchozí nastavení používá **32 pozorovaných period a čtyři průměry křížového spektra**. Automatické plánování cílí přibližně na 32 vzorků pozorované periody a zvolí délku záznamu jako mocninu dvou v mezích desky a paměti. Záznam delší než 30 minut je odmítnut.

Počet period je cílem plánování, nikoli přísnou podmínkou skutečného záznamu. Kratší záznam se použije, pokud jeho skutečná rychlost a délka bezpečně rozliší signál a obsahují nejméně **16 pozorovaných period**. Skutečný počet je uveden v **Data** a CSV; dokončený sweep oznámí omezení cílového počtu. Pokud není splněno Fourierovo minimum, ovládání podle skutečné rychlosti ADC prodlouží záznam, dovolí-li to paměť, nebo upraví vzorkovací požadavek s omezeným počtem opakování. Neplatné zesílení či fáze se nepřijímají.

Odhad pro **bod s nejnižší frekvencí** a **celý sweep** nyní počítá s timeoutem rychlého automatického triggeru **F_A_**, průměrováním a ustálením (nejméně tři fyzické periody), nikoli jen s optimistickým časem záznamu. Zahrnuje nahrání průběhu a přenos záznamů podle nahlášené rychlosti UART, pokud se používá. Latence USB, potvrzování bloků, zpracování a režie příkazů se zjišťují z dokončených bodů a odhad zpřesňují; geometrie generátoru se ukládá do cache, aby aktualizace neopakovaly hledání Best fit. Před změřením neznámé režie USB/přístroje na ni UI výslovně upozorňuje. Odhad není zárukou času dokončení. Ideální výchozí bod 10 Hz používá Fs = 320 Hz a N = 1024; rozpočet akvizice s ustálením a rychlým automatickým triggerem je přibližně **25,9 s před započtením přenosu a režie přístroje**.

Po stisku **Cancel** vyčkejte, až se dočtou čekající odpovědi přístroje a stav potvrdí zrušení; teprve potom spouštějte další sweep. Po úspěšném dokončení zrušení lze znovu začít bez opětovného připojení. **Zavření modulu během sweepu nebo timeout přístroje vyžaduje před dalším spuštěním opětovné připojení desky**: odpovědi protokolu nemají identifikátory transakcí, a proto je nutné pozdní odpovědi bezpečně oddělit od nového sweepu novým připojením. Samotné znovuotevření okna nebo načtení session tento požadavek neodstraní.

Načtení session obnoví nastavení, ale **nikdy samo nespustí sweep**. Starší nastavení vzorků na periodu se ignoruje; hodnoty mimo aktuální napěťové meze nebo limity period a ustálení jsou odmítnuty s chybou, nikoli tiše omezeny při načítání. Doba ustálení zůstává v uložených datech v milisekundách kvůli kompatibilitě. Volba společného grafu se ukládá; session bez této volby zachová oddělené grafy. **Unwrap phase** odstraní umělé skoky na ±180° volbou nejbližší větve po 360°: například +170° následovaných −170° zobrazí jako +190°, tedy souvislou změnu +20°. Mění větev zobrazení, nikoli změřenou fázi; CSV zachovává zabalenou i rozbalenou hodnotu. Při velkých rozestupech bodů nebo prudké změně fáze může být volba větve nejednoznačná.

#### Čtení a export výsledků

Záložka **View** vedle **Connection** obsahuje **Unwrap phase**, **Cursors A/B**, **Gain + phase in one plot** a **Uncertainty band**. Toto ovládání zobrazení zůstává dostupné i během sweepu, zatímco nastavení sweepu, akvizice a zapojení jsou uzamčena. Hodnoty kurzorů zůstávají pod grafy.

Dva Bodeho grafy nad sebou zobrazují zesílení v dB a relativní fázi ve stupních proti **skutečné kladné frekvenci generátoru**. Ta se může od požadované frekvence lišit kvůli kvantování hodin a děliček. Volba **Gain + phase in one plot** zobrazí oba průběhy ve společném grafu: zesílení na **levé ose v dB**, fázi na **pravé ose ve stupních**. Zesílení je plnou čarou, fáze přerušovanou. Oba průběhy i čáry, popisky a hodnoty kurzorů používají **barvu CH1**. Přepnutí zachovává měření, rozbalení fáze i pozice kurzorů. Osa X se při vymazání výsledků nebo zahájení sweepu nastaví podle zvoleného frekvenčního rozložení na lineární nebo logaritmickou.

Volba **Uncertainty band** zobrazí kolem obou průběhů stínované pásmo trojnásobku přibližné kombinované standardní nejistoty v barvě CH1. Funguje v oddělených i společných grafech a ve výchozím stavu je **vypnuta**. Volba se ukládá; starší session bez této položky pásma nezapnou. Podrobnosti jsou v tooltipu tlačítka, bez dalšího popisku pod ním. Odhad používá změřenou kvadratickou koherenci **C** a skutečný počet průměrovaných záznamů **M** v daném bodě, nikoli později změněné nastavení průměrování:

- Rozptyl z koherence: **rC = sqrt((1 − C) / (2 × M × C))**.
- Krok 12bitové kvantizace je **q = napěťový rozsah ADC / 4095**. Pro váhy flat-top okna **w** má jedna složka fázoru standardní nejistotu bílého kvantizačního šumu **s = q × sqrt(sum(w²) / 6) / sum(w)**. Dolní mez přenosu je **rQ = s × sqrt(1 / referenceRMS² + 1 / responseRMS²) / sqrt(2 × M)**.
- Skutečná délka záznamu a pozorovaná frekvence určují konzervativní mez chyby DFT **b** pro izolovaný tón, odvozenou ze zrcadlové záporné frekvence a prosakování při odečtení průměru. Mez se přenese přes poměr reference/odezva, uvažuje se rovnoměrné rozdělení a **nesnižuje se průměrováním**.
- Kombinovaná relativní nejistota: **r = sqrt(max(rC, rQ)² + b² / 3)**. Kvantizace tvoří dolní mez; nepřičítá se jako další náhodná složka ke koherenci, která již tento šum může obsahovat.
- Standardní nejistota zesílení: **σgain ≈ (20 / ln(10)) × r dB**.
- Standardní nejistota fáze: **σphase ≈ (180 / π) × r stupňů**.

Vzorce udávají přibližnou **kombinovanou standardní nejistotu jedné sigmy**; zobrazené meze jsou **zesílení ± 3 × σgain** a **fáze ± 3 × σphase**. Smíšený model **nezaručuje 99,7% pokrytí ani absolutní přesnost**. Předpokládá stacionární lineární odezvu, nezávislé záznamy a bílý nezávislý kvantizační šum. Při nízké koherenci nebo malém počtu průměrů je méně spolehlivý. Nezahrnuje nelinearitu či kalibraci zesílení ADC, časový posun kanálů, zatížení, aliasing harmonických ani další systematické chyby. Mez DFT předpokládá izolovaný sinusový tón; neomezuje rušení ani aliasované harmonické. Koherence rovná jedné již nevynutí nulovou šířku pásma, pokud jsou dostupné příspěvky kvantizace nebo DFT.

Jsou nutná alespoň **dvě průměrování** a **C > 0**. Neznámý počet průměrů, jediné průměrování nebo nulová koherence mají výslovný stav nedostupného odhadu místo zavádějícího pásma s nulovou šířkou. Stínování spojuje sousední body s dostupným odhadem a jinde ponechává mezery; osamocený bod stínovanou plochu nemá. Pásmo fáze respektuje **Unwrap phase**; v zabaleném zobrazení se ořízne na ±180° a rozdělí v místech přechodu přes tuto hranici.

Vedlejší mřížka usnadňuje čtení mezilehlých hodnot. Propojené **kurzory A/B** se pohybují plynule v obou grafech. Frekvence A, B i jejich rozdíl používají vhodnou jednotku SI (například Hz, kHz nebo MHz) se **třemi desetinnými místy**, včetně nulového a záporného rozdílu. Mezi měřenými body interpolují zesílení v dB a zobrazenou fázi lineárně v prostoru zvolené frekvenční osy (logaritmus frekvence pro logaritmickou osu, frekvenci pro lineární osu). Hodnoty kurzorů jsou interpolované odhady, nikoli další měření; export sweepu zachovává pouze měřené body.

Záložka **Data** a **Export CSV** obsahují požadovanou i skutečnou frekvenci, naprogramované buzení Vpp, skutečnou vzorkovací frekvenci Fs, délku záznamu N, zesílení, zabalenou i rozbalenou fázi, RMS měřeného tónu na CH1/CH2, koherenci a skutečný počet průměrů. Tabulka Data nezobrazuje sloupce nejistoty; CSV navíc obsahuje **kombinované standardní nejistoty zesílení/fáze na úrovni jedna sigma** a stav odhadu, i když je stínování vypnuto. Sloupce CSV jsou `averages`, `gain_stddev_db`, `phase_stddev_deg` a `uncertainty_status`; dostupný odhad má stav `approximate_combined_1_sigma`, nedostupný odhad prázdná číselná pole a vysvětlení. Stav pro agenta obsahuje skutečné `averages` a objekt `uncertainty` s dostupností, `standard_deviations: 3`, `model: coherence_quantization_flattop`, odhady pro jednu sigmu a polovičními šířkami pásem pro tři sigmy (`gain_half_width_db`, `phase_half_width_degrees`) nebo důvodem nedostupnosti. Frekvence ve stavu agenta i CSV zůstávají v Hz bez zaokrouhlení zobrazení. Koherence ukazuje konzistenci mezi průměrováními, není certifikátem přesnosti; zejména jediné průměrování spolehlivost měření neprokazuje.

Sloupec **DAC samples/period** v záložce Data uchovává počet nahraných vzorků generátoru na periodu pro každý změřený bod, včetně dvou- a třívzorkových period. Jde o jiný údaj než délka záznamu ADC **N**. CSV přidává `generator_samples_per_period` jako poslední sloupec a stejné pole obsahuje každý změřený bod ve stavu pro agenta.

Analýza používá **cílený Fourierův spektrální vzorek s flat-top oknem na skutečné frekvenci generátoru**, nikoli nejvyšší špičku FFT. Před výpočtem odhadu přenosu se průměrují křížová spektra a výkony reference i odezvy. Větší nesouvisející špička se tedy nepovažuje automaticky za budicí signál; rušení, ořezání nebo nedostatečná reference přesto mohou měření znehodnotit.

#### Podvzorkování a relativní fáze

**Allow undersampling (alias mode)** je pro nové session ve výchozím stavu **zapnuto**. Používejte je pouze pro **stacionární sinusový signál s omezeným pásmem**; pokud tyto podmínky neplatí, vypněte je. Uložené session zachovají svou výslovnou volbu zapnuto/vypnuto. Analýza zohledňuje znaménko aliasové frekvence a opravuje odpovídající orientaci fáze. Podvzorkování **nerozšiřuje analogovou šířku pásma ani neodstraňuje harmonické DAC**: harmonické složky, šum a další signály se mohou přeložit na měřený tón.

Modul ověřuje **skutečnou vzorkovací frekvenci vrácenou přístrojem**, nikoli pouze požadovanou hodnotu. V aliasovém režimu může provést **až osm opakovaných pokusů s rozladěnou vzorkovací frekvencí**, aby našel použitelný záznam. Pokud skutečná hodnota stále nesplňuje požadavky na vzorkování, měření skončí výslovnou chybou místo přijetí neplatného výsledku. Tyto pokusy nezaručují měřitelnost libovolné fyzické frekvence.

Ruční ovládání skew již není dostupné. Fáze představuje změřený relativní fázový posun CH2/CH1; rozdíly časování kanálů a analogového vstupu se automaticky nekalibrují. Hodnoty skew ze starší session se při načtení nového ovládání ignorují. Grafy nedokládají kalibrovanou přesnost amplitudy/fáze, zaručenou použitelnou analogovou šířku pásma ani ověření na hardware.

## 16A. Bus: I2C a SPI (NUCLEO-G474RE, EX)

V okně **Bus** můžete nezávisle ovládat dvě sběrnice. V režimu **Controller** deska
řídí přenos, v režimu **Listener** pasivně sleduje existující zapojení. Otevření okna,
přepnutí záložky ani obnovení nastavení přenos nespustí. Pokud stejné piny používá
logický analyzátor, nejdříve je uvolněte. Zapojení najdete také na záložce **Help**.

### Zapojení

Používejte **logické úrovně 3,3 V a společnou zem**. Šipky ukazují směr signálu.
Obě linky I2C potřebují externí pull-up rezistory na 3,3 V. PB8 slouží i jako BOOT0:
pokud deska čte tento pin při resetu, připojte pull-up na SCL až po spuštění.
Nepřipojujte současně dva aktivní řadiče.

```text
I2C Controller       zařízení         I2C Listener         stávající sběrnice
PB8 D15  <---------> SCL              PB8 D15  <---------- SCL
PB9 D14  <---------> SDA              PB9 D14  <---------- SDA
GND      ----------- GND              GND      ----------- GND

SPI Controller       periferie        SPI Listener         stávající sběrnice
PB13 CN10-30 ------> SCK              PB13 CN10-30 <------ SCK
PB15 CN10-26 ------> MOSI             PB15 CN10-26 <------ MOSI
PA10 D2      <------ MISO             PA10 D2      <------ MISO
PB5  D4      ------> CS0              PB5  D4      <------ CS (volitelně)
PA8  D7      ------> CS1              GND          ------- GND
PD2  CN7-4   ------> CS2
GND          ------- GND
```

### Ovládání

- **I2C Controller:** zvolte 100 nebo 400 kHz a stiskněte **Initialize**. Vyhledání
  adres (**Scan**) může ovlivnit připojená zařízení. Zadávejte neposunuté adresy
  0x08–0x77. Pro přímý přenos zvolte **None (raw)** a nastavte registr na 0, jinak
  vyberte 8bitový nebo 16bitový registr. Číst i zapisovat lze 1–256 bajtů. Data lze
  vynechat jen při zápisu samotné adresy registru. Periodicky lze číst až ze čtyř
  adres, jedna úloha na adresu. Před vyhledáváním zařízení tyto úlohy zastavte.
- **SPI Controller:** zvolte režim 0–3, pořadí bitů, takt a pouze potřebné výstupy CS
  aktivní v nule. Po inicializaci vyberte jeden CS a odešlete 1–256 bajtů. Řadič
  vždy používá 8bitová slova. Například při odeslání `9F 00 00 00` obdržíte všechny
  čtyři bajty. Každý CS může mít jednu periodickou úlohu.
- **Listener:** připojte vstupy paralelně a stiskněte **Start listening**. I2C čeká
  na START. Detail řádku ukazuje ACK/NACK a opakovaný START. Poslední NACK při čtení
  je normální. U SPI nastavte správný režim, pořadí bitů a šířku slova (4–16 bitů,
  výchozí 8). S CS0 se čeká na novou aktivaci. Bez CS se skupiny určují podle pauz,
  ale nelze zaručit zarovnání slov ani určit zařízení. **Resync** zahájí novou
  skupinu. Rychlé hrany mohou uniknout i bez hlášeného přetečení.

**Pause live** pozastaví jen automatické načítání. **Next** načte jednu dávku. Každá
fronta na desce pojme 16 záznamů a při zaplnění zahodí nejstarší. Sledujte zvlášť
zahozené záznamy, vynechané termíny a přetečení při snímání. **Clear view** smaže
jen místní historii. **Clear MCU buffer** zahodí nevyčtené záznamy vybrané sběrnice,
při volbě **All** obou sběrnic. **Stop** zachová frontu. Před **Release** ji dočtěte, protože
uvolněním pinů se nevyčtená data zahodí. Před změnou režimu piny uvolněte.

> Při výpadku aplikace nebo prohlížeče může napájená deska dál periodicky vysílat.
> Před spuštěním zkontrolujte data TX, CS a periodu. Před odpojením použijte
> **Stop both** a ověřte, že se obě sběrnice zastavily.

## 17. Konflikty modulů a pinů

Sniffy sleduje aktivní využití zdrojů a pinů. To má pro uživatele praktické dopady:

- některé moduly nelze používat současně,
- zapnutí jednoho modulu může dočasně zablokovat jiný,
- pinout v modulu Device pomáhá konflikt najít,
- při změně aktivních modulů se mapování pinů aktualizuje.

Pokud se modul nechová podle očekávání, vždy nejdřív zkontrolujte:

- zda už jiný modul neobsadil potřebný pin,
- zda je modul skutečně aktivní,
- zda je připojená správná deska a správný firmware.

> *POZN: Hardwarové kolize s výbavou desky*
>
> *Na vývojových deskách Nucleo bývá často z výroby osazena uživatelská LED dioda, která je pevně spojená s konkrétním pinem mikrokontroléru. Pokud je funkce aktivního modulu (například výstup Arb. generátoru) namapována právě na tento pin, připájená LED začne působit jako zátěž. Výsledným symptomem bývá znatelně oříznuté výstupní napětí na daném kanálu a fakt, že LED na desce svítí nebo poblikává. Pokud na takovém pinu potřebujete pracovat s plným napěťovým rozsahem nebo bez zkreslení, je nutné LED diodu (případně její předřadný rezistor či odpovídající propojku) z desky opatrně odpájet.*

## 18. Session a rozložení pracovního prostoru

### Co session obsahuje

Session ukládá:

- geometrii hlavního okna,
- stav dock widgetů,
- rozložení jednotlivých modulů,
- konfigurace modulů,
- stav aktivace modulů,
- stav levého menu.

### Automatické ukládání

Při ukončení práce s připojeným zařízením se session ukládá automaticky pod jménem zařízení do aplikační konfigurační složky.

### Ruční ukládání a načtení

V Settings -> General lze session ručně:

- uložit do JSON souboru,
- načíst z JSON souboru.

### Obnova po připojení

Po připojení zařízení může aplikace:

- neobnovit nic,
- zeptat se,
- obnovit session automaticky.

To se řídí volbou Restore session after startup.

### Kde aplikace ukládá lokální soubory

Sniffy používá standardní aplikační konfigurační adresář operačního systému. Do něj ukládá několik důležitých souborů:

- `settings.ini`: základní nastavení aplikace, například motiv, volbu obnovy session, e-mail, token a jeho platnost,
- `sessions/<název_zařízení>.json`: automaticky nebo ručně uložené session pro konkrétní desku,
- `<MCU_UID>.bin`: lokální cache firmware staženého pro konkrétní zařízení,
- `<MCU_UID>.manifest.json`: metadata k odpovídající cachované binárce.

Z uživatelského pohledu je dobré vědět:

- session jsou uložené per zařízení, takže dvě různé desky mohou mít rozdílné rozložení i konfigurace,
- firmware cache je svázaná s konkrétním MCU UID,
- přenesení těchto souborů mezi různými deskami nedává smysl,
- pokud řešíte rozbitou session nebo podivné staré rozložení, bývá nejrychlejší zkontrolovat/smazat právě tyto lokální soubory.

### Kdy dává smysl lokální soubory smazat nebo vyčistit

Ruční zásah do lokálních souborů má smysl hlavně v těchto situacích:

- session se načítá chybně po větší změně verze aplikace,
- chcete začít s čistým rozložením bez starých docků a pozic,
- testujete více variant firmware a nechcete používat starou cache,
- přecházíte na jinou pracovní konfiguraci a chcete si odstranit staré uživatelské stopy.

> Doporučení: pokud mažete session nebo firmware cache ručně, dělejte to vždy při zavřené aplikaci.

![Dialog s dotazem na obnovu uložené session](assets/images/session_restore_quest.png)

## 19. Řešení typických problémů

### Aplikace nevidí desku

Zkontrolujte:

- USB kabel a napájení,
- ST-Link ovladač,
- u Linuxu udev pravidla,
- že deska opravdu běží se Sniffy firmware.

### Aplikace hlásí demo mode

To znamená, že firmware nepotvrdil plný autentizovaný režim. Zkontrolujte login, token nebo licenční stav desky.

### Flash firmware selhává

Zkontrolujte:

- že jste přihlášení (nebo nahrajte bezplatné demo firmware, které přihlášení nevyžaduje),
- že deska odpovídá očekávanému MCU,
- že používáte verzi Sniffy kompatibilní s firmware,
- že jiná aplikace nedrží ST-Link.

### Session se neobnovuje správně

Zkontrolujte:

- nastavení Restore session after startup,
- volbu Smart session layout and geometry,
- že máte skutečně uloženou session pro danou desku,
- zda nejde o výrazně starší session neodpovídající nové verzi aplikace.

### Některý modul je neaktivní nebo se hned zavře

Obvykle jde o jednu z těchto příčin:

- firmware daný modul nepodporuje,
- modul je v konfliktu s jiným aktivním modulem,
- zařízení je v omezeném režimu,
- došlo k problému v handshaku po připojení.

## 20. Pokročilé použití: Agent Bridge a sniffy-mcp

Tato kapitola je určená pro pokročilé uživatele, kteří chtějí aplikaci ovládat skripty, AI agentem nebo přes MCP.

### Co je Agent Bridge

Agent Bridge je lokální IPC vrstva uvnitř desktopové aplikace. Aplikace ji podle kódu spouští automaticky a zpřístupňuje funkce přes named pipe.

Vlastnosti:

- běží lokálně, neotevírá síťový port,
- používá JSON-RPC 2.0,
- změny provedené agentem se projeví v běžném GUI,
- umí ovládat zařízení, moduly i číst data.

### sniffy-mcp

Součástí projektu je i Python balíček sniffy-mcp, který slouží jako klient a MCP server.

#### Instalace publikované verze

```bash
pip install "sniffy-mcp[mcp] @ https://sniffy.cz/sniffy_mcp_latest.php?format=wheel"
```

```powershell
$meta = Invoke-RestMethod https://sniffy.cz/scripts/sniffy_mcp_latest.php?format=json
pip install "sniffy-mcp[mcp] @ $($meta.wheel_url)"
```

#### Lokální vývojová instalace

```bash
cd packages/sniffy_mcp
pip install -e .
pip install -e ".[mcp]"
```

#### Co lze ovládat

- scan a connect zařízení,
- start a stop modulů,
- konfigurace osciloskopu,
- čtení scope dat a měření,
- ovládání Sync PWM,
- ovládání Counter,
- ovládání Arb/PWM generatoru,
- Pattern gen.,
- Voltage source,
- Voltmeter a jeho datalogger.

#### Kdy se to hodí

- automatické testy,
- AI asistované měření,
- opakovatelné sekvence konfigurace,
- vzdáleně řízené laboratorní workflow na jednom PC.

Pro úplný přehled metod a CLI příkladů použijte přibalené dokumentace:

- [agentbridge/README.md](../agentbridge/README.md)
- [packages/sniffy_mcp/README.md](../../packages/sniffy_mcp/README.md)

## 21. Doporučený první pracovní scénář

Pokud chcete Sniffy rychle vyzkoušet bez zbytečného bloudění, použijte tento postup:

1. Připojte desku a ověřte její nalezení v modulu Device.
2. Zobrazte pinout a zkontrolujte, kam připojíte sondu nebo výstup.
3. Otevřete Oscilloscope a ověřte základní akvizici signálu.
4. Otevřete Voltmeter a zkontrolujte napětí na stejném nebo jiném kanálu.
5. Uložte session, aby se stejné rozvržení příště obnovilo.
6. Až potom začněte používat firmware update, Pattern gen. nebo AI automatizaci.

### Doporučené pracovní návyky

- Před prvním měřením na nové desce si vždy otevřete Device a zkontrolujte pinout.
- Před flashováním firmware zavřete jiné ST nástroje, které by mohly držet ST-Link.

## 22. Shrnutí

Sniffy je víceúčelové desktopové prostředí, které propojuje konfiguraci STM32 Nucleo desek, měření, generování signálů, firmware management a pokročilou automatizaci.

Pro běžného uživatele jsou nejdůležitější čtyři oblasti:

- spolehlivě připojit správnou desku,
- rozumět pinům a konfliktům modulů,
- používat session a firmware update bezpečně,
- vybrat správný modul pro konkrétní úlohu.
