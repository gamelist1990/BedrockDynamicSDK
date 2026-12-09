# 1.26.70.3 · Windows x64

- 対象EXE SHA-256: `e99c0e8dbc6b0993b8f12f2a47fafaa55f9129be36a55297c1b956968b9b6981`
- .text SHA-256: `c82bb5de264ddefec2b75cd9ad132cfc4857f15df46f2bf8cc995d5a1f14bf27`
- 対応状態: 現行開発・ビルド対象。101シンボル中3件が runtime verified（Keyboard::feed / GameCore::keyboardEvent / MouseDevice::feed、BOL 実機観測つき）、残り98件は candidate。`sub_76A710` は未解決で SDK は fail closed。レイアウトは9件を継承、14件は RVA 再導出まで drop。
- シンボル数: 101
- プロトコル: 1.26.60 を継承（1.26.70.3向け protocol 差分は未確認のため）
- 備考: 全Modビルド（DLL 15本＋Loader）と BOL での CheckSig 検証（101 probe / 101 entry-guard hit / 11 hooks）確認済み（2026-12-09）。BOL がステージする exe は PE ヘッダの2バイト（SizeOfStackReserve）が書き換わり file SHA が変わるが、.text SHA は同一で text-hash-match として受理される。
