# Tekken Tag Rollback

**0.1.0-beta.3 · Windows x64, Linux(신규)** · TheWishin의 오픈 소스 프로젝트입니다.

철권 태그 토너먼트에서 캐릭터 두 명으로 팀을 꾸려 PC로 대전해 보세요.
본인이 소유한 **Tekken Tag Tournament USA (SLUS-20001 v2.00)** 정품 디스크의 ISO 파일이 필요합니다. 배포 파일에는 게임, 디스크 이미지, BIOS가 들어 있지 않습니다.

Linux 또는 Steam Deck에서는 먼저 [Linux와 Steam Deck](LINUX.md)를 읽어 주세요.

1. `TekkenTag-Rollback-v0.1.0-beta.3-Windows-x64.zip` 전체를 파일 저장이 가능한 새 폴더에 푸세요. Python과 컴파일러가 들어 있어 다른 런처나 도구는 필요 없습니다.
2. **Start Tekken Tag Rollback.cmd** 파일을 열고 **빌드 → 찾아보기…**에서 ISO를 선택한 다음 **게임 빌드**를 누르세요. 빌드 후에도 ISO를 그대로 두세요.
3. **오프라인 플레이**로 먼저 확인하세요. 친구와 대전하려면 **온라인 플레이**에서 같은 로비에 접속한 다음 **접속 중인 플레이어 → 도전**을 이용하세요. 두 사람 모두 같은 버전이 필요하며, 로비가 이를 확인합니다.

**첫 공개 베타입니다.** 온라인 대전에는 운영 중인 로비가 필요합니다. 대전은 롤백 방식입니다. 내 버튼은 바로 화면에 나타나고, 상대가 다르게 움직였으면 화면을 고칩니다. Tekken Tag는 Tekken 5보다 더 좋은 PC가 필요합니다. 대전이 매끄럽지 않으면 **설정 → 온라인 넷코드 → 입력 지연**을 선택하세요. 모든 x64 CPU에서 결과가 일치하는지는 아직 검증되지 않았습니다.

[빠른 시작](QUICKSTART.md) · [조작법](CONTROLS.md) · [온라인 대전](ONLINE.md) · [개인정보](PRIVACY.md) · [문제 해결](TROUBLESHOOTING.md) · [알려진 문제](KNOWN_ISSUES.md) · [자주 묻는 질문](FAQ.md) · [변경 내역](CHANGELOG.md) · [다른 언어](../README.md)

## 프로젝트와 라이선스

ps2-web-recomp 도구가 내 PC에서 게임 코드를 변환합니다. 이 프로젝트는 Tekken5NativeRecomp와 IronGS Core를 기반으로 합니다. 게임 실행 프로그램에는 GNU GPL v3가 적용되며 런처, 로비 클라이언트 등에는 각각의 라이선스가 적용됩니다. [제3자 고지](../../../release/THIRD_PARTY_NOTICES.md)를 참조하세요. 디스크와 디스크에서 생성한 코드는 해당 라이선스의 적용 대상이 아니므로 공유하지 마세요.

Tekken은 Bandai Namco Entertainment의 상표입니다. 이 비공식 프로젝트는 Bandai Namco 또는 Sony Interactive Entertainment의 후원이나 승인을 받지 않았습니다.
