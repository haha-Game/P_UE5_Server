# AIServer

Visual Studio에서 `AIServer.sln`을 열고 **Debug / x64**로 빌드합니다. 기존 ServerCore 프로젝트(IOCP, PacketSession, JobQueue, JobTimer)를 참조합니다. 네이티브 C++ 서버이며 Unreal Editor나 Behavior Tree 에셋을 실행하지 않습니다.

## 실행

`powershell -ExecutionPolicy Bypass -File C:\Moon\UE5_Server\Tools\Start-GameServers.ps1`

AIServer와 GameServer를 실행한 뒤 S1을 실행합니다. 기본 연결은 GameServer → `127.0.0.1:7778`입니다. 클라이언트는 기존 GameServer 연결만 사용합니다. 다른 PC 배포를 위한 인증/주소 설정은 이번 범위에 포함되지 않습니다.

## 처리 흐름

1. GameServer의 Room JobQueue가 약 100ms마다 현재 몬스터·보스·플레이어·NPC 상태를 AIServer로 보냅니다.
2. AIServer의 세션별 AIWorld JobQueue에서 탐지, 경로, 배회, 추적, 스킬/패턴 선택을 계산합니다.
3. AIServer가 이동·공격 의도를 GameServer로 반환합니다.
4. GameServer가 대상, 생존, 사거리, 쿨다운, 위치 변화, 세대 번호를 검사합니다. HP/피해/스킬 실행/보스 장판/사망/리스폰의 최종 권한은 GameServer에 있습니다.
5. 기존 공개 패킷과 추가 S_NPC_STATE로 클라이언트에 알립니다. 클라이언트는 위치 보간, 애니메이션, 이펙트와 UI를 표시합니다.

분리 대상: 일반 몬스터·보스의 행동 결정, 필드/파티 AI, 투기장 AI, 마을 주민 이동. 플레이어 입력과 최종 피해 적용은 GameServer가 처리합니다. 마법 유도탄·궁수 화살의 이동 및 대상 충돌 판정은 AIServer가 처리합니다.

## 통신과 장애 처리

기존 4바이트 PacketHeader(size/id) + protobuf 방식을 사용합니다. 내부 패킷 30000=Hello, 30001=WorldFrame, 30002=DecisionFrame. 버전과 데이터 해시가 일치해야 시작합니다. 프레임은 분할 전송하며 한 번에 하나만 처리하고 오래된 응답은 폐기합니다. AI 서버가 끊기면 새 행동 결정을 멈추고 재접속합니다. 이미 시작한 시전/장판과 게임 전투 시간은 GameServer에서 계속 진행합니다. 재연결 시 최신 상태로 다시 시작하며 배회 경로/무작위 선택 메모리는 새로 만듭니다.

## 데이터

기존 GameServer/Data/PveWorld.pb와 AIServer/Data/TownAI.pb를 사용합니다. 빌드 후 각 실행 파일 옆에 복사됩니다. TownAI는 현재 맵의 내비게이션 경로를 추출한 데이터입니다. 지형/통행로가 바뀌면 경로를 재추출하고 양쪽 데이터를 함께 배포해야 합니다. NPC 한 명은 유효 경로가 없어 정지하며 입장 안내 NPC도 정지합니다.

Shared/AIProtocol.proto 변경은 AIServer 빌드 시 bundled protoc로 생성됩니다. 공개 클라이언트 패킷 변경은 기존 Common/protoc-21.12-win64/bin/GenPackets.bat 흐름을 사용합니다.

## 로그

실행 스크립트 로그는 상위 프로젝트 `.scratch/ai-server` 아래에 저장합니다. `AI frame`은 AIServer 계산 시간, `AI applied`는 GameServer가 응답을 적용한 시간입니다. Debug 빌드 수치는 최종 성능 수치가 아닙니다.

## 투사체 (내부 프로토콜 v2)

WorldFrame.projectiles는 룸 연결에 속한 투사체 ID, 발사 위치/시각, 현재 대상 위치, 속도/반경, 수명을 전달합니다. AIWorld마다 투사체 상태를 보관하며, AIBrain은 이전/다음 위치와 대상의 이동을 이용한 상대 이동 구간-구체 충돌을 계산합니다. Decision.kind=3의 MOVE/ATTACK/RESET은 각각 비행/명중/만료입니다. 현재 대상 충돌용이며 Unreal 월드의 벽·지형 삼각형 충돌을 복제한 물리 엔진은 아닙니다.

GameServer는 해당 룸의 발사 기록, 대상 세대·생존, 경기 상태, 결과 중복과 응답 기한을 검사합니다. 명중 승인 후에만 피해를 적용하고 S_PVE_EVENT type=10으로 동일 투사체 ID(notice)를 전송합니다. 필드 발사 type=3의 notice 및 투기장 CAST 메시지 마지막 필드에 ID가 포함됩니다. S1은 비행만 예측하여 그리고 이 결과로 폭발을 표시합니다. 근접 타격과 장판의 시간/범위 판정은 기존 GameServer 처리입니다.

AI 연결 종료 시 비행 중 피해를 취소하고, 연결되지 않은 상태의 새 원거리 발사를 허용하지 않습니다. 재생성된 대상에는 이전 투사체 피해를 적용하지 않습니다. 클라이언트 공개 protobuf 필드와 룸/파티 구조는 변경하지 않았지만 위 이벤트 의미를 사용하므로 S1도 함께 빌드해야 합니다.
