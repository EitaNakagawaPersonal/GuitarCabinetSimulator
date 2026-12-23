# SpeakerSim

## ビルド方法 (GitHub Actions)
1. GitHubで新しいリポジトリを作り、このフォルダの中身をすべてアップロードします(.github フォルダを含む)。
2. 「Actions」タブで build の完了を待ちます。
3. 実行結果の下部「Artifacts」から Windows 版と Mac 版をダウンロードします。

## 手元のMacでビルドする場合
Xcode と CMake を入れて、このフォルダで次を実行します。

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

## 使い方
- 起動後、Options > Audio/MIDI Settings で入出力機器を選びます。ギターは入力1です。
- 入力がミュートされている場合は解除します。ハウリングを防ぐため、ヘッドホンを使い、音量を下げてから操作してください。
- Load IR でキャビネットのIR(wav)を読み込めます。
- Mac版は未署名のため、初回は「システム設定 > プライバシーとセキュリティ」で許可が必要な場合があります。
