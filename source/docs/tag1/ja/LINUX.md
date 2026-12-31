# Linux と Steam Deck で Tekken Tag Rollback を遊ぶ

これは新しい機能です。これまでに Ubuntu 24.04 と GE-Proton 11-20、proton-cachyos 11.0 で、ランチャー、ゲームのビルド、対戦、
Windows PC とのオンライン対戦を確認しました。ただし、実際のグラフィックカードがない仮想マシンでの確認です。グラフィックカード、
音、コントローラー、Steam Deck はまだ試していません。うまく動いた場合も、ぜひ結果を教えてください。ランチャーの **問題を報告** が
ログをまとめます。

Proton が必要です。Steam から無料で入ります。GE-Proton と proton-cachyos でも動きます。Proton がない場合は、起動スクリプトが知らせて
インストールを案内します。

1. 名前が `Linux-x64.tar.gz` で終わるファイルをダウンロードし、ホームフォルダーの中に展開します。Windows 用 zip も中身は同じで、
   そのまま使えます。
2. `play-on-linux.sh` を起動します。右クリックして「プログラムとして実行」を選ぶか、そのフォルダーのターミナルで
   `bash play-on-linux.sh` と入力します。最初の起動は1分ほどかかります。
3. ランチャーで自分のディスクイメージを選び、**ゲームをビルド** を一度押します。終わったら **オフラインプレイ** を押します。

**Steam Deck と Steam:** デスクトップモードの Steam で「非Steamゲームを追加」を選び、`play-on-linux.sh` を指定します。互換ツールは
設定しないでください。スクリプトが自動で行います。

**メニューに追加:** `bash play-on-linux.sh --shortcut`

**起動しない、画面がおかしい場合:** 別の Proton を試してください。`bash play-on-linux.sh --list` で一覧を表示し、
`bash play-on-linux.sh --use 名前` で切り替え、`--use auto` で元に戻します。`--reset` は Proton のフォルダーを作り直します。`--stop` は、応答しなくなったプログラムを終了します。ログは
`logs/launcher/linux-start.log` です。

オンラインでは Windows と同じプログラムを使うので、Windows のプレイヤーとも対戦できます。更新はランチャーから行えます。
