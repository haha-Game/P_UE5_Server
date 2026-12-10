# Unreal Engine · C++ IOCP 서버 포트폴리오

Unreal Engine 클라이언트와 C++ IOCP 게임 서버를 자체 TCP 패킷 통신으로 연동한 프로젝트입니다. 게임 서버의 요청 검증, 룸 단위 작업 처리, 구역별 워커 배정, AOI, 별도 AI 서버 연동을 중심으로 구성했습니다.

> 코드와 서버 구조 검토를 위한 저장소입니다. 게임 에셋(`S1/S1/S1/Content/Asset`)은 포함하지 않아, 이 저장소만으로는 전체 게임 화면을 정상적으로 재현할 수 없습니다.

## 전체 구조

```mermaid
flowchart LR
    Client[Unreal Engine 클라이언트] <-->|TCP · Protocol Buffers| Game[C++ IOCP 게임 서버]
    Dummy[더미 클라이언트] <-->|동일 게임 프로토콜| Game
    Game <-->|월드 상태 · 행동 및 명중 결과| AI[별도 AI 서버]
    Web[웹 운영 도구] -->|추가 · 퇴장 · 상태 조회| Dummy
    Web -->|프로세스 실행 · 종료| Game
    Web -->|프로세스 실행 · 종료| AI
```

| 구성 요소 | 역할 |
| --- | --- |
| Unreal Engine 클라이언트 | 입력 전달, 서버 상태 수신, 캐릭터·전투·UI 표시 |
| 게임 서버 | 접속 관리, 요청 검증, 룸·파티·전투 상태 관리, 결과 전송 |
| AI 서버 | 길찾기, 몬스터·보스 등의 행동 결정, 투사체 이동과 대상 명중 계산 |
| 더미 클라이언트 | 실제 클라이언트와 같은 프로토콜로 접속·이동·스킬 사용 재현 |
| 웹 운영 도구 | 서버 실행 상태 확인, 더미 실행과 구역별 인원 관리 |

## 주요 구현

### 1. TCP 패킷 통신과 서버 검증

자체 TCP 패킷 통신으로 Unreal Engine 클라이언트와 C++ IOCP 게임 서버를 연결했습니다. Protocol Buffers로 접속, 이동·방향, 스킬, 체력, 채팅 관련 메시지를 정의했습니다.

클라이언트의 전투 요청은 게임 서버에서 대상 상태, 사거리, 마나, 스킬 재사용 대기시간 등을 검증한 뒤 처리합니다. 피해와 상태 변경은 게임 서버에서 적용하고, 승인·거절 및 처리 결과를 클라이언트에 전달합니다.

### 2. 룸 관리와 파티별 인스턴스

`Room`과 Job Queue를 기반으로 룸별 작업을 분리하고, `RoomManager`에서 룸 생성과 수명을 관리합니다. 사막 필드와 사원 룸을 유지하며, 최종 보스방인 `FinalSanctum`은 파티별 독립 인스턴스로 생성합니다.

보스 인스턴스는 플레이어, 진행 중인 룸 전환, 입장 예약이 없을 때 정리합니다. 룸 전환 시에는 파티 정보와 PvE 스킬 재사용 대기시간 등 필요한 상태를 목적지 룸으로 이어받도록 처리했습니다.

### 3. 룸 직렬 처리와 구역별 워커 배정

같은 룸의 이동·전투 등 상태 변경 작업은 `SerialRegionQueue`를 통해 한 번에 하나씩 실행합니다. 필드의 플레이어 요청은 현재 위치에 해당하는 구역 워커 큐로 배정하며, 구역 전용 워커 또는 공용 워커가 실행합니다. 어느 워커가 실행하더라도 같은 룸의 상태 변경은 직렬성을 유지합니다.

플레이어별 요청 순서를 관리하고, 앞선 요청이 반영된 뒤 다음 요청의 구역을 결정합니다. 구역 경계를 넘어 이동한 경우에도 갱신된 위치를 기준으로 후속 요청을 배정합니다.

### 4. AOI와 전송 범위 분리

AOI(Area of Interest)를 적용해 주변 플레이어와 몬스터의 상태를 각 클라이언트에 전달합니다. 룸에서 위치 정보를 읽기 전용 스냅샷으로 만들고, 구역별 작업이 이를 공유해 주변 대상을 병렬로 탐색합니다.

탐색 결과는 룸 큐로 돌려보내 이전 관심 목록과 비교합니다. 플레이어의 진입·이탈은 생성·제거 패킷으로 알리고, 몬스터 관심 목록이 바뀌면 해당 클라이언트의 PvE 상태를 갱신합니다. 진입·이탈 반경을 다르게 두어 경계에서 관심 대상이 반복적으로 바뀌는 현상을 줄였습니다.

채팅은 같은 룸 전체에 전달하고, 파티원 정보는 AOI 거리와 관계없이 전달하도록 전송 범위를 구분했습니다.

### 5. 별도 AI 서버와 게임 서버 연동

사막 필드 몬스터의 길찾기, 몬스터·보스의 행동 결정, 투사체 이동 및 대상 명중 계산을 별도 AI 서버에서 처리하도록 구성했습니다. 게임 서버와 AI 서버 사이의 통신 패킷을 설계하고 연동했습니다.

게임 서버는 월드 상태를 보내고 AI 서버의 계산 결과를 받아 반영합니다. 이동 결과는 좌표 유효성, 이동 거리, 대상 상태 등을 검증합니다. 투사체 결과는 응답 프레임과 투사체 ID, 만료 여부 등을 확인하고, 피해 적용 시 대상의 생존 상태와 세대 정보 등을 다시 확인합니다. 최종 피해와 게임 상태 변경은 게임 서버가 담당합니다.

### 6. 더미 클라이언트와 웹 운영 도구

실제 클라이언트와 같은 패킷으로 접속·이동·스킬 사용을 재현하는 더미 클라이언트를 구성했습니다. 웹 운영 도구에서는 구역별로 더미를 추가하고, 구역별 접속 인원과 대기 인원, 게임 서버·AI 서버의 실행 상태를 확인할 수 있습니다.

더미 전체 퇴장, 더미 프로그램 종료, 게임 서버·AI 서버의 시작과 종료를 지원합니다. 더미 테스트 결과에는 이동 응답 시간, 스킬 승인, 비정상 연결 종료, 상태 스냅샷 불일치 등을 기록합니다.

## 코드 안내

| 경로 | 확인할 내용 |
| --- | --- |
| [ServerCore](UE5_Server/Server/ServerCore) | IOCP, 세션, 송수신 버퍼, Job Queue |
| [Room.cpp](UE5_Server/Server/GameServer/Room.cpp) · [RoomManager.cpp](UE5_Server/Server/GameServer/RoomManager.cpp) | 요청 배정, 룸 전환, 인스턴스 수명 관리 |
| [SerialRegionQueue.h](UE5_Server/Server/GameServer/SerialRegionQueue.h) · [RegionWorkers.h](UE5_Server/Server/GameServer/RegionWorkers.h) | 룸 직렬 실행과 구역 워커 처리 |
| [RoomAoi.cpp](UE5_Server/Server/GameServer/RoomAoi.cpp) | 읽기 전용 스냅샷, 병렬 관심 대상 탐색, 결과 반영 |
| [RoomPve.cpp](UE5_Server/Server/GameServer/RoomPve.cpp) · [RoomParty.cpp](UE5_Server/Server/GameServer/RoomParty.cpp) | 전투 검증, 피해 적용, 파티 상태 전송 |
| [RoomAI.cpp](UE5_Server/Server/GameServer/RoomAI.cpp) · [AIConnection.cpp](UE5_Server/Server/GameServer/AIConnection.cpp) | AI 서버 통신과 결과 검증 |
| [AIProtocol.proto](AIServer/Shared/AIProtocol.proto) · [AIBrain.cpp](AIServer/Source/AIBrain.cpp) | 서버 간 메시지, AI 행동·투사체 계산 |
| [게임 통신 프로토콜](UE5_Server/Server/Common/protoc-21.12-win64/bin/Protocol.proto) | 클라이언트·서버 메시지 정의 |
| [Unreal 클라이언트](S1/S1/S1/Source/S1) | 네트워크 수신, 게임 상태 표시, 입력·UI |
| [DummyClient](UE5_Server/Server/DummyClient) · [RegionPlayerPanel](Tools/RegionPlayerPanel) | 더미 시뮬레이션과 웹 운영 도구 |
