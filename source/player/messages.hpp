// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ps2g {

enum class Problem { graphics, boot, match, stuck, save, playing, settings };

inline const char *message(Problem problem, const std::string &language) {
    // Match the primary language of both launcher tags (pt-BR) and Windows locales.
    enum { en, de, es, fr, pt, ja, ko };
    static constexpr std::string_view tags[] = {"en", "de", "es", "fr", "pt", "ja", "ko"};
    static constexpr WORD ids[] = {LANG_ENGLISH, LANG_GERMAN, LANG_SPANISH, LANG_FRENCH,
                                    LANG_PORTUGUESE, LANG_JAPANESE, LANG_KOREAN};
    const auto ui = language.empty() ? PRIMARYLANGID(GetUserDefaultUILanguage()) : 0;
    auto tag = language.substr(0, language.find_first_of("-_"));
    for (char &c : tag)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    int lang = en;
    for (int i = en; i <= ko; ++i)
        if (ui == ids[i] || tag == tags[i]) lang = i;

    static constexpr const char *text[][ko + 1] = {
        { // graphics
            "The game could not open a window. Try another renderer or turn off fullscreen in the launcher.",
            "Das Spielfenster konnte nicht geöffnet werden. Wähle im Launcher einen anderen Renderer oder schalte den Vollbildmodus aus.",
            "No se pudo abrir la ventana del juego. Prueba otro motor gráfico o desactiva la pantalla completa en el lanzador.",
            "Impossible d’ouvrir la fenêtre du jeu. Dans le lanceur, changez de moteur de rendu ou désactivez le plein écran.",
            "Não foi possível abrir a janela do jogo. No inicializador, tente outro renderizador ou desative a tela cheia.",
            "ゲームのウィンドウを開けませんでした。ランチャーで別のレンダラーを選ぶか、フルスクリーンをオフにしてください。",
            "게임 창을 열 수 없습니다. 런처에서 다른 렌더러를 선택하거나 전체 화면을 끄세요."
        },
        { // boot
            "The game could not start. Check the disc image in the launcher and rebuild the game.",
            "Das Spiel konnte nicht gestartet werden. Prüfe im Launcher das Disc-Abbild und erstelle das Spiel neu.",
            "No se pudo iniciar el juego. Comprueba la imagen del disco en el lanzador y vuelve a compilar el juego.",
            "Impossible de démarrer le jeu. Vérifiez l’image disque dans le lanceur et recompilez le jeu.",
            "Não foi possível iniciar o jogo. Confira a imagem do disco no inicializador e compile o jogo novamente.",
            "ゲームを起動できませんでした。ランチャーでディスクイメージを確認し、ゲームをビルドし直してください。",
            "게임을 시작할 수 없습니다. 런처에서 디스크 이미지를 확인하고 게임을 다시 빌드하세요."
        },
        { // match
            "The match could not start. Check the match settings and try again.",
            "Der Kampf konnte nicht gestartet werden. Prüfe die Kampfeinstellungen und versuche es erneut.",
            "No se pudo iniciar el combate. Comprueba los ajustes del combate e inténtalo de nuevo.",
            "Impossible de lancer le combat. Vérifiez les paramètres du combat et réessayez.",
            "Não foi possível iniciar a luta. Confira as configurações da luta e tente novamente.",
            "対戦を開始できませんでした。対戦設定を確認し、もう一度お試しください。",
            "대전을 시작할 수 없습니다. 대전 설정을 확인하고 다시 시도하세요."
        },
        { // stuck
            "The game stopped responding. Restart it from the launcher.",
            "Das Spiel reagiert nicht mehr. Starte es über den Launcher neu.",
            "El juego dejó de responder. Reinícialo desde el lanzador.",
            "Le jeu ne répond plus. Redémarrez-le depuis le lanceur.",
            "O jogo parou de responder. Reinicie o jogo pelo inicializador.",
            "ゲームが応答しなくなりました。ランチャーからゲームを再起動してください。",
            "게임이 응답하지 않습니다. 런처에서 게임을 다시 시작하세요."
        },
        { // save
            "Could not save your progress. Check free disk space and make sure you can write to the save folder.",
            "Dein Fortschritt konnte nicht gespeichert werden. Prüfe den freien Speicherplatz und die Schreibrechte für den Ordner „save“.",
            "No se pudo guardar tu progreso. Comprueba el espacio libre y los permisos de escritura de la carpeta «save».",
            "Impossible d’enregistrer votre progression. Vérifiez l’espace libre et les droits d’écriture du dossier « save ».",
            "Não foi possível salvar seu progresso. Confira o espaço livre e a permissão de gravação na pasta “save”.",
            "進行状況を保存できませんでした。ディスクの空き容量と「save」フォルダーへの書き込み権限を確認してください。",
            "진행 상황을 저장할 수 없습니다. 디스크 여유 공간과 ‘save’ 폴더의 쓰기 권한을 확인하세요."
        },
        { // playing
            "The game is already running. Close its window before starting it again.",
            "Das Spiel läuft bereits. Schließe das Spielfenster, bevor du es erneut startest.",
            "El juego ya está en marcha. Cierra su ventana antes de volver a iniciarlo.",
            "Le jeu est déjà lancé. Fermez sa fenêtre avant de le relancer.",
            "O jogo já está em execução. Feche a janela do jogo antes de iniciá-lo novamente.",
            "ゲームはすでに起動しています。ゲームのウィンドウを閉じてから、もう一度起動してください。",
            "게임이 이미 실행 중입니다. 게임 창을 닫은 후 다시 시작하세요."
        },
        { // settings
            "The launch settings are invalid. Check them in the launcher and try again.",
            "Die Starteinstellungen sind ungültig. Prüfe sie im Launcher und versuche es erneut.",
            "Los ajustes de inicio no son válidos. Revísalos en el lanzador e inténtalo de nuevo.",
            "Les paramètres de démarrage sont incorrects. Vérifiez-les dans le lanceur et réessayez.",
            "As configurações de inicialização são inválidas. Confira os ajustes no inicializador e tente novamente.",
            "起動設定が正しくありません。ランチャーで設定を確認し、もう一度お試しください。",
            "시작 설정이 올바르지 않습니다. 런처에서 설정을 확인하고 다시 시도하세요."
        }
    };
    return text[static_cast<int>(problem)][lang];
}

}
