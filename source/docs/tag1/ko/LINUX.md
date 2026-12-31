# Linux와 Steam Deck에서 Tekken Tag Rollback 플레이하기

새로운 기능입니다. 지금까지 Ubuntu 24.04에서 GE-Proton 11-20과 proton-cachyos 11.0으로 런처, 게임 빌드, 대전, Windows PC와의
온라인 대전을 확인했습니다. 실제 그래픽 카드가 없는 가상 머신에서 확인한 결과입니다. 그래픽 카드, 소리, 컨트롤러, Steam Deck은
아직 테스트하지 못했습니다. 잘 되는 경우에도 결과를 알려 주세요. 런처의 **문제 신고**가 로그를 모아 줍니다.

Proton이 필요합니다. Steam에서 무료로 설치됩니다. GE-Proton과 proton-cachyos도 사용할 수 있습니다. Proton이 없으면 시작
스크립트가 알려 주고 설치를 안내합니다.

1. 이름이 `Linux-x64.tar.gz`로 끝나는 파일을 내려받아 홈 폴더 안의 폴더에 압축을 풉니다. Windows용 zip도 내용이 같으므로 그대로
   사용할 수 있습니다.
2. `play-on-linux.sh`를 시작합니다. 마우스 오른쪽 버튼을 눌러 "프로그램으로 실행"을 고르거나, 그 폴더의 터미널에서
   `bash play-on-linux.sh`를 입력합니다. 처음 시작할 때는 1분 정도 걸립니다.
3. 런처에서 직접 소유한 디스크 이미지를 고르고 **게임 빌드**를 한 번 누릅니다. 그다음 **오프라인 플레이**를 누릅니다.

**Steam Deck과 Steam:** 데스크톱 모드의 Steam에서 "Steam에 등록되지 않은 게임 추가"를 고르고 `play-on-linux.sh`를 선택합니다. 호환성
도구는 설정하지 마세요. 스크립트가 알아서 합니다.

**메뉴에 추가:** `bash play-on-linux.sh --shortcut`

**시작되지 않거나 화면이 이상하면:** 다른 Proton을 써 보세요. `bash play-on-linux.sh --list`는 목록을 보여 주고,
`bash play-on-linux.sh --use 이름`은 앞으로 그것을 사용하며, `--use auto`는 원래대로 돌립니다. `--reset`은 Proton 폴더를 새로
만듭니다. `--stop`은 응답하지 않는 프로그램을 종료합니다. 로그는 `logs/launcher/linux-start.log`입니다.

온라인에서는 Windows와 같은 프로그램을 쓰므로 Windows 플레이어와도 대전할 수 있습니다. 업데이트는 런처에서 받습니다.
