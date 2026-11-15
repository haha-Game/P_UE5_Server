# DummyClient 가상 플레이어

## 직접 입력하는 창

`C:\Moon\UE5_Server\Tools\Open-DummyClient.cmd`를 더블클릭합니다. GameServer/AIServer가 실행되어 있어야 합니다.

- `30` 입력 후 Enter: 30명 순차 접속, 계속 자동 이동·사냥.
- `10` 또는 `50`도 같은 방식이며2~50명 선택 가능.
- `1` 입력 후 Enter: 이 창에서 접속시킨 봇만 전부 퇴장. 본인과 기존필드AI는 유지.
- 다시 인원수를 입력하면 새 봇을 접속시킴. 현재봇이 있으면 먼저1로 정리.
- `0` 입력 후 Enter: 봇 퇴장 후 프로그램 종료.

이 모드에는90초 자동 종료가 없습니다. 이동·사냥은1로 퇴장시키거나0으로 종료할 때까지 계속됩니다.

## 시간 제한 자동 측정

먼저 GameServer와 AIServer를 실행하고, S1 실제 클라이언트는 하나만 켭니다.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Moon\UE5_Server\Tools\Run-DummyLoad.ps1 -Count 10 -Seconds 90
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Moon\UE5_Server\Tools\Run-DummyLoad.ps1 -Count 30 -Seconds 90
powershell -NoProfile -ExecutionPolicy Bypass -File C:\Moon\UE5_Server\Tools\Run-DummyLoad.ps1 -Count 50 -Seconds 90
```

인원은1~50명, 실행 시간은10~3600초입니다. 각 실행은100ms 간격으로 접속하고 지정 시간이 지나면 게임 퇴장 후 소켓 연결을 종료합니다. 실제 접속자보다 테스트 프로그램의 부하가 과장되지 않게 Release 빌드를 사용합니다. 두 실행을 동시에 돌리지 말고 이전 실행이 끝난 뒤 시작합니다.

Visual Studio의 기존 Server.sln에서 DummyClient를 Release/x64로 빌드합니다. 필요한 PveWorld.pb는 빌드 시 실행파일 옆에 복사됩니다. 직접 실행하려면:

```powershell
C:\Moon\UE5_Server\UE5_Server\Server\Binaries\Release\DummyClient.exe --count 30 --seconds 90 --report C:\Moon\UE5_Server\.scratch\dummy-load\manual-30.json
```

## 플레이 동작

각 봇은 별도TCP/IOCP 세션으로 일반계정 로그인 → 4직업 순환 선택 → 캐릭터 생성 → 파티/전투 상태 구독을 수행합니다. 이름은 Load30_1 같은 형식이며 언리얼의 일반 플레이어로 보입니다. 필드에 이미 있는 서버 AI 18명과 별개입니다.

서버의 몬스터 상태와 HP/마나를 읽고 일반 몬스터를 선택합니다. 내비게이션 노드 경로를420cm/s로 이동하고 최대10Hz로 C_MOVE를 보냅니다. 사거리·마나·쿨다운을 확인하고1~8스킬을 순환하며 C_PVE_REQUEST를 보냅니다. 시전 승인/취소/발사 응답을 처리하고 캐스팅 중에는 이동하지 않습니다. 죽으면 서버의 부활 응답을 기다립니다. 보스 구역/투기장은 자동 사냥 경로에서 제외하며, 막힌 경로는30초간 건너뜁니다. 관리자 권한이나 위치 순간이동으로 사냥을 시작하지 않습니다.

## 측정

`.scratch/dummy-load`에 결과JSON, stdout/stderr로그, 프로세스CPU/메모리CSV가 생성됩니다.

- move_echo: 이동 송신부터 본인 S_MOVE 수신까지 왕복 시간. 새 패킷 없이 원래 좌표/방향/상태를 대응시킵니다.
- cast_ack: 스킬 요청부터 시전 승인 이벤트까지 시간.
- snapshot_consensus_frames: 동일 시퀀스의 전체 몬스터 스냅샷을 모든봇이 수신하고 비교한 횟수.
- snapshot_hash_mismatches: 같은 시퀀스 상태가 다른 경우.0이어야 합니다.
- unique_monster_deaths_observed: 실행 중 관측한 몬스터 사망 세대 수. 다른 실제 플레이어가 사냥하면 그 처치도 포함하므로 개인 킬수와 다릅니다.
- casts_cancelled: 대상 사망/사거리 이탈 등 게임 규칙에 따른 취소이며 무조건 오류는 아닙니다.
- CPUCorePercent: 논리코어 한개 기준100%. PC 전체 CPU%와는 다릅니다.

한 스레드가 IOCP 수신과 봇 상태를 소유해 데이터 경쟁을 피합니다. RunData는 세션을 소유하지 않으며 종료 시 새 행동을 멈추고 퇴장/Disconnect 완료를 처리합니다.

## 범위

이 테스트는 동일PC의 loopback 서버 통신 시험입니다. 네트워크 지연/유실을 재현하지 않고, 머리 없는 클라이언트는 렌더링·실제 입력·물리 충돌 전체를 실행하지 않습니다. 내비게이션 기반 경로를 따르지만 실제 Unreal 이동 컴포넌트와 완전히 같은 시뮬레이션은 아닙니다. 실제 화면의 모션/이펙트와 외부PC 네트워크 품질은 별도 확인이 필요합니다. 맵·에셋과 기존 전투 규칙을 수정하지 않습니다.

## 지면 높이와 경사

더미의 현재 XY 위치에서 `DummyGround.bin`의 높이를 보간해 이동 패킷의 Z를 계산합니다. 이 데이터는 S1 사막 필드의 실제 정적 충돌 표면에 반지름 42cm 캡슐 하단 구를 스윕하여 추출했고, 캡슐 반높이 96cm 및 바닥 간격 2.15cm를 반영합니다. 경로 목적지의 Z로 미리 올라가거나 내려가지 않습니다. 정지·전투 중에도 현재 지면 높이를 유지합니다.

`DummyClient/Data/DummyGround.bin`은 빌드 시 실행 파일 옆에 복사됩니다. 파일이 없거나 손상되면 잘못된 높이로 실행하지 않고 오류를 표시합니다. 샘플이 없는 구간·급경사·큰 단차를 가로지르는 경로는 제외합니다. 주변 AOI에 살아 있는 몬스터가 없으면 가까운 내비게이션 지점으로 순찰하며 표적을 찾습니다.

현재 사막 필드의 고정 충돌 지형용 데이터입니다. 맵의 충돌 지형을 나중에 변경하면 높이 데이터도 다시 추출해야 합니다. Unreal 전체 물리 시뮬레이션(동적 발판·다른 캐릭터와 밀기 등)을 복제하는 기능은 아닙니다. 기존 이동/전투 패킷 형식은 그대로입니다.

## 경로 변경과 원격 이동 표시

경로를 다시 계산할 때 현재 위치가 첫 경로 구간 위에 있고 다음 지점까지 지면 검사를 통과하면, 이미 지나온 시작 노드로 되돌아가지 않고 다음 노드로 이어갑니다. 구간 바깥이나 막힌 지형에서는 이 생략을 하지 않습니다. 결과 JSON의 `path_start_skips`는 이 불필요한 되돌아가기를 방지한 횟수입니다. 경로 지점 도착 시의 바라보는 방향도 남은 거리 0벡터가 아니라 실제 이동한 방향을 사용합니다.

S1 원격 플레이어는 표시 시점의 바로 앞뒤 두 위치를 보간합니다. 같은 게임 프레임에 여러 이동 패킷이 도착하면 그 시각의 최신 위치 하나만 보관합니다. 네트워크 지연이 버퍼보다 길면 마지막 위치에서 기다리며, 패킷 형식과 0.22초 표시 지연은 변경하지 않았습니다.
