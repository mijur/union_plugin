# LaresDialogFix: plugin Union 1.0m do Gothic II: Noc Kruka

Plugin naprawia **znikające i blokujące się dialogi Laresa** związane z prowadzeniem
bohatera: na farmę Onara, z ornamentem Vatrasa do Saturasa (portal, dodatek)
oraz do gęstego lasu na wschodzie (ornamenty dla Nefariusa, dodatek).

Przeznaczony dla polskiej wersji **Gothic II: Noc Kruka 2.6 ze Steam** z zainstalowanym
**Union 1.0m**. **Działa na istniejących zapisach gry.** Nie trzeba zaczynać nowej gry.

## Co jest naprawiane

| # | Błąd w oryginalnych skryptach | Skutek w grze | Poprawka |
|---|---|---|---|
| 1 | Warunek `DIA_Lares_GoNow` (`(LaresGuide_ZuOnar == FALSE) \|\| (LaresGuide_ZuOnar != LOG_SUCCESS)`) | Gdy Lares raz odprowadził Cię na farmę Onara, opcja **„Dobra, chodźmy.”** znika na zawsze. Nie da się z nim pójść z ornamentem do Saturasa ani do lasu na wschodzie. | Dialog jest dostępny, dopóki jest dokąd iść. Opcja „Na farmę Onara.” nie wraca po dotarciu na farmę. |
| 2 | Dialogi dotarcia do celu sprawdzają `Npc_GetNearestWP(self) == "..."` (dokładnie jeden waypoint) | Lares dochodzi na miejsce, ale staje kawałek obok, na przykład przepychając się z potworem. Dialog się nie odpala i Lares stoi tam bez końca (farma, wszystkie etapy drogi do portalu, wejście do lasu, ornament w lesie). | Wystarczy, że Lares stoi w promieniu 7 m od punktu docelowego. |
| 3 | Można było zmienić cel w trakcie prowadzenia na farmę | Dialog „A więc jesteśmy” potrafił wyskoczyć w trakcie innej wędrówki (do portalu lub lasu) i odesłać Laresa do miasta. | W trakcie prowadzenia do portalu albo do lasu dialog farmy się nie odpala. Niedokończone prowadzenie na farmę można w każdej chwili wznowić przez „Dobra, chodźmy.”. |
| 4 | Odpowiedź „Nie. Możesz już sobie iść.” przy wejściu do lasu | Opcja „Zapuśćmy się w ten gęsty las na wschodzie.” znika na zawsze, choć ornament w lesie nie został jeszcze przestawiony. | Opcja wraca, dopóki ornament w lesie nie jest przestawiony. |
| 5 | Zablokowane stany w starych zapisach | Na przykład dialog etapu został już „powiedziany”, a prowadzenie nadal na niego czeka. | Przy każdym wczytaniu zapisu plugin naprawia niespójne stany, a w konsoli Union pojawia się komunikat o tym, co naprawił. |

## Dlaczego działa na starych zapisach

Plugin **nie podmienia `Gothic.dat`**. Przechwytuje w silniku dwie funkcje:

* `oCInfo::InfoConditions()` (0x00703950): warunki 11 dialogów Laresa są liczone w C++.
  Wszystkie pozostałe dialogi w grze działają bez zmian.
* `oCInfo::Info()` (0x00703970): poprawia listę celów w „Dobra, chodźmy.”.

Plugin korzysta tylko ze zmiennych skryptów, które już są w każdym zapisie
(`LaresGuide_ZuOnar`, `LaresGuide_ZumPortal`, `LaresGuide_OrnamentForest` itd.).
Nie dodaje własnych danych do zapisu, więc **można go w każdej chwili usunąć** i grać dalej.

Plugin sam się wyłącza (i pisze o tym w konsoli Union), jeśli wykryje inne
skrypty, na przykład modyfikację albo „nieoficjalną łatkę”, w której te błędy są już poprawione.

## Instalacja

1. Zainstaluj **Union 1.0m** (oraz zalecany przez Union pakiet poprawek).
2. Pobierz `LaresDialogFix.dll`: z zakładki **Actions** tego repozytorium
   (artefakt *LaresDialogFix*) albo zbuduj sam (patrz niżej).
3. Skopiuj `LaresDialogFix.dll` do folderu gry:
   ```
   Gothic II\System\Autorun\LaresDialogFix.dll
   ```
   (Folder `Autorun` utwórz, jeśli go nie ma.) Możesz też spakować plik do archiwum
   `.vdf`/`.mod` (np. GothicVDFS) ze ścieżką `System\Autorun\LaresDialogFix.dll` i wrzucić je do `Gothic II\Data\`.
4. Uruchom grę i wczytaj zapis. W konsoli Union (jeśli jest włączona) pojawi się
   `LaresDialogFix: aktywny.`

### Wskazówki do gry na starym zapisie

* Jeśli Lares stoi „zawieszony” na farmie, przy wejściu do lasu albo na drodze do portalu,
  po prostu do niego podejdź. Dialog dotarcia odpali się sam.
* Jeśli straciłeś opcję „Dobra, chodźmy.” po wizycie na farmie Onara, porozmawiaj z Laresem w porcie.
  Opcja wróci, o ile masz ornament dla Saturasa albo zadanie od Nefariusa.
* Jak w oryginale, Lares prowadzi tylko w rozdziałach 1–2 i dopiero, gdy ktoś go zastąpi w porcie
  albo zostanie rozwiązana sprawa zaginionych ludzi.

## Budowanie

Wymagania: **Visual Studio 2022** z komponentem „Programowanie aplikacji klasycznych w C++” (toolset v143).

1. Otwórz `UnionProject.sln`.
2. Wybierz konfigurację **`G2A Release`** i platformę **`x86`**.
3. Build: wynikiem jest `G2A Release\LaresDialogFix.dll`.

Z wiersza poleceń (Developer Command Prompt):

```bat
msbuild UnionProject.sln /m /p:Configuration="G2A Release" /p:Platform=x86
```

Każdy push na GitHub buduje DLL automatycznie (GitHub Actions, `.github/workflows/build.yml`).

## Pliki

* `UnionProject/Plugin/plugin.cpp`: cały kod poprawek.
* `UnionProject/UnionSDK`, `UnionProject/GothicAPI`: oficjalny szablon Union SDK
  ([Gratt-5r2/UnionProject](https://github.com/Gratt-5r2/UnionProject), licencja GNU GPL).

## Źródła analizy

* Oryginalne polskie skrypty G2NK: `DIA_VLK_449_Lares.d` (projekt G2MDK-PolishScripts).
* Lista poprawek „nieoficjalnej łatki” do G2NK (wpis: *„po tym, jak Lares odprowadzi
  bohatera do Onara, nie traci się możliwości pójścia z nim do magów Wody lub do lasu na wschodzie”*).
