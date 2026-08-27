# 게임 서버 레지스트리 설계

작성일: 2026-08-27

## 1. 개요

웹 서버가 **열려 있는 게임 방의 목록을 관리**하도록 확장한다. 언리얼 리슨 서버는 방을 열 때 자기 주소를 웹 서버에 등록하고, 클라이언트는 웹 서버에서 목록을 받아 접속한다. 로그인 시 접속 대상이 등록된 방인지 확인한다.

웹 서버는 **방 목록 관리자(디렉터리)일 뿐 게임 트래픽의 경유지가 아니다.** 클라이언트는 목록에서 얻은 주소로 언리얼 서버에 직접 접속한다.

### 해결하려는 문제

현재 `WebServerURL`이 `http://127.0.0.1:5000`으로 하드코딩되어 있어 웹 서버와 게임이 같은 PC에 있을 때만 동작한다. 또한 접속할 서버 IP를 사람이 손으로 입력해야 하고, 그 주소가 실제로 열려 있는지 확인할 방법이 없다.

### 목표

1. 리슨 서버가 방을 열 때 자기 IP를 웹 서버에 등록한다.
2. 클라이언트 로그인 시 접속 대상이 등록된 방일 때만 통과시킨다.
3. 클라이언트가 열려 있는 방 목록을 받아 골라서 접속한다.
4. 다른 PC에서도 웹 서버를 바라볼 수 있도록 주소를 설정 가능하게 하고, 방법을 README에 남긴다.

### 범위 밖

- 데디케이티드 서버 빌드 (리슨 서버만 다룬다)
- 세션 토큰 / 로그인 상태 유지
- 방 정원, 인원 수 표시, 방 이름 입력
- HTTPS, 비밀번호 전송 보안
- NAT 통과, 포트포워딩 자동화

## 2. 용어

| 용어 | 뜻 |
|---|---|
| 웹 서버 | `Server/app.py`. Flask + MySQL. 인증과 방 목록을 담당 |
| 게임 서버 | 언리얼 리슨 서버. `OpenLevel("Lobby", "Listen")`로 열린 프로세스 |
| 방 | 등록된 게임 서버 하나. `game_servers` 테이블의 행 하나 |
| 방장 | 방을 연 사용자 계정 |

## 3. 아키텍처

```
                 ┌──────────────────────────┐
                 │   웹 서버 (Flask+MySQL)   │
                 │  인증 · 방 목록 관리       │
                 └──────────────────────────┘
                    ▲                    ▲
        등록/하트비트│                    │로그인+검증, 목록 조회
                    │                    │
        ┌───────────┴──────┐   ┌─────────┴────────┐
        │  언리얼 리슨 서버 │◄──│  언리얼 클라이언트 │
        │   (방장 PC)      │   │                  │
        └──────────────────┘   └──────────────────┘
                  게임 트래픽 (UDP 7777, 직접 연결)
```

웹 서버는 게임 트래픽 경로에 없다. 등록된 IP는 클라이언트가 어디로 접속할지 알려주는 주소일 뿐이다.

## 4. 데이터 모델

`Server/schema.sql`에 테이블을 추가한다. 기존 `users`는 변경하지 않는다.

```sql
CREATE TABLE IF NOT EXISTS game_servers (
  idx            INT AUTO_INCREMENT PRIMARY KEY,
  ip             VARCHAR(45) NOT NULL,
  port           INT         NOT NULL,
  host_user_id   VARCHAR(32) NOT NULL,
  server_key     CHAR(32)    NOT NULL,
  last_heartbeat DATETIME    NOT NULL,
  UNIQUE KEY uk_addr (ip, port),
  CONSTRAINT fk_host FOREIGN KEY (host_user_id) REFERENCES users(user_id)
);
```

### 설계 근거

**닉네임을 저장하지 않는다.** `users.nickname`이 이미 있으므로 목록 조회 시 `JOIN`한다. 복사해두면 닉네임 변경 시 두 곳이 어긋난다.

**`server_key`를 둔다.** 하트비트와 등록 해제를 주소만으로 받으면 아무나 남의 방을 죽일 수 있다. 등록 시 `secrets.token_hex(16)`으로 32자 키를 발급하고 이후 요청은 이 키로 식별한다.

**`UNIQUE (ip, port)`.** 한 주소에 방은 하나뿐이다. `ON DUPLICATE KEY UPDATE`는 만료된 행이 남아 있을 때만 실제로 덮어쓴다 — 살아 있는 행이 있으면 그 앞의 소유권 확인 단계에서 409 `address_taken`으로 막히기 때문이다 (§5).

**`VARCHAR(45)`.** IPv6 최대 표기 길이를 담을 수 있는 값이다.

### 상수

```python
SERVER_TTL_SECONDS = 30    # 이 시간 넘게 하트비트가 없으면 죽은 방
DEFAULT_GAME_PORT  = 7777  # 언리얼 기본 포트
```

### 유령 방 정리

별도 배치 작업 없이 `/servers`와 `/server/register` 진입 시 정리한다.

```sql
DELETE FROM game_servers WHERE last_heartbeat < NOW() - INTERVAL 30 SECOND;
```

하트비트는 10초 주기이므로 두 번 연속 놓쳐야 제거된다. 일시적인 지연으로 방이 사라지지 않는다.

## 5. 웹 서버 API

기존 응답 규약을 그대로 따른다. 성공은 `{"result": "ok", ...}`, 실패는 `{"result": "fail", "reason": "..."}`.

### 새 실패 사유

| reason | HTTP | 뜻 |
|---|---|---|
| `server_not_found` | 404 | 그 주소에 열린 방이 없다 |
| `invalid_server_key` | 404 | 그 키에 해당하는 방이 없다 |
| `address_taken` | 409 | 그 주소에 이미 살아 있는 방이 있다 |

### POST /server/register

요청: `{user_id, passwd, ip, port}`

1. 네 값이 모두 있는지 확인 → 없으면 400 `bad_request`
2. 계정 확인 (`/login`과 같은 조회문) → 실패 시 401 `invalid_login`
3. 만료된 행 삭제
4. `(ip, port)`에 아직 행이 남아 있으면 409 `address_taken` (소유자가 누구든)
5. `server_key = secrets.token_hex(16)`
6. `INSERT ... ON DUPLICATE KEY UPDATE host_user_id, server_key, last_heartbeat`

응답: `{"result": "ok", "server_key": "..."}`

비밀번호를 받는 이유는 방장 닉네임을 목록에 실으려면 그 계정의 소유자임을 확인해야 하기 때문이다. 확인이 없으면 아무나 남의 이름으로 방을 열 수 있다.

만료 행을 지운 뒤에도 남아 있는 행은 살아 있는 방이다. 이 확인이 없으면 로그인만 통과하면 아무나 남의 방 주소를 덮어쓸 수 있어 `server_key`가 소유권 식별자로서 의미를 잃는다.

**같은 계정이라도 막는다.** 서버는 "PIE를 껐다 켠 재등록"과 "이미 돌고 있는데 또 여는 것"을 구분할 방법이 없다 — 둘 다 같은 계정·같은 주소·살아 있는 행으로 똑같이 보인다. 덮어쓰기를 허용하면 먼저 연 쪽의 `server_key`가 조용히 무효화되어 하트비트가 끊기고, 목록은 아무도 붙을 수 없는 주소를 가리키게 된다. 정상 종료는 등록 해제를 보내므로 곧바로 다시 열 수 있고, 강제 종료여도 TTL이 지나면 풀린다.

### POST /server/heartbeat

요청: `{server_key}`

1. `SELECT idx FROM game_servers WHERE server_key = %s` → 없으면 404 `invalid_server_key`
2. `UPDATE game_servers SET last_heartbeat = NOW() WHERE server_key = %s`

응답: `{"result": "ok"}`

**조회와 갱신을 나누는 이유**: pymysql의 `rowcount`는 기본적으로 "변경된 행 수"를 돌려준다. 같은 초 안에 하트비트가 두 번 오면 `NOW()` 값이 같아 변경이 일어나지 않고 `rowcount`가 0이 된다. 이 값으로 존재 여부를 판단하면 살아 있는 방을 `invalid_server_key`로 잘못 거절한다. 조회를 먼저 해서 모호함을 없앤다.

### POST /server/unregister

요청: `{server_key}`

`DELETE FROM game_servers WHERE server_key = %s` → `rowcount == 0`이면 404 `invalid_server_key`

`DELETE`의 `rowcount`는 실제 삭제된 행 수이므로 그대로 써도 된다.

응답: `{"result": "ok"}`

### GET /servers

1. 만료된 행 삭제
2. ```sql
   SELECT s.ip, s.port, u.nickname
     FROM game_servers s
     JOIN users u ON u.user_id = s.host_user_id
    ORDER BY s.idx;
   ```

응답:
```json
{"result": "ok", "servers": [{"ip": "192.168.0.15", "port": 7777, "nickname": "홍길동"}]}
```

### POST /login (확장)

요청: `{user_id, passwd, server_ip?, server_port?}`

1. `user_id`, `passwd` 확인 → 없으면 400 `bad_request`
2. 계정 조회 → 실패 시 401 `invalid_login`
3. `server_ip`가 있으면:
   - `server_port`가 없으면 7777
   - 만료된 행 삭제
   - `SELECT 1 FROM game_servers WHERE ip = %s AND port = %s` → 없으면 404 `server_not_found`
4. 응답: `{"result": "ok", "nickname": ..., "level": ...}`

`server_ip`는 선택 항목이다. 방을 열 때와 목록만 볼 때는 생략한다.

**계정 확인이 먼저다.** 비밀번호가 틀렸는데 `server_not_found`가 돌아오면 사용자가 원인을 잘못 짚는다.

## 6. 언리얼 구조

### 파일

기존 `DataGameInstanceSubsystem`이 `Source/L20260713_Day03/` 바로 아래에 있으므로 새 파일도 같은 위치에 둔다.

| 파일 | 상태 | 역할 |
|---|---|---|
| `WebApiClient.h/.cpp` | 신규 | HTTP + JSON 전송. UObject 아님 |
| `ServerRegistrySubsystem.h/.cpp` | 신규 | 등록 · 하트비트 · 해제 · 목록 |
| `ServerListWidget.h/.cpp` | 신규 | 방 목록 화면 |
| `DataGameInstanceSubsystem.h/.cpp` | 수정 | 인증. config화, 로그인 확장 |
| `Title/TitleWidgetBase.h/.cpp` | 수정 | 방 열기 흐름, 목록 버튼, 접속 실패 처리 |
| `Title/TitlePC.h/.cpp` | 수정 | 목록 위젯 열고 닫기 |
| `L20260713_Day03.Build.cs` | 수정 | `"Sockets"` 추가 |

### 책임 분리

```
WebApiClient (전송)
   ├── UDataGameInstanceSubsystem  (인증)
   └── UServerRegistrySubsystem    (레지스트리)
```

`DataGameInstanceSubsystem`은 현재 180줄에 인증 상태와 HTTP 전송을 함께 들고 있다. 등록 · 하트비트 · 타이머 · 목록까지 넣으면 400줄에 세 책임이 섞인다. 전송만 떼어내고 그 위에 두 서브시스템을 나란히 둔다.

`WebServerURL`은 인증 쪽에만 두고, 레지스트리는 게임 인스턴스에서 인증 서브시스템을 얻어 읽는다. 설정을 두 곳에 두는 것보다 낫다.

### WebApiClient

기존 `SendJsonRequest`의 본문을 그대로 옮기고 GET 변형을 더한다.

```cpp
namespace WebApi
{
    using FOnJsonResponse = TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)>;

    void PostJson(const FString& BaseUrl, const FString& Endpoint,
                  const TSharedRef<FJsonObject>& Body, FOnJsonResponse OnComplete);

    void Get(const FString& BaseUrl, const FString& Endpoint, FOnJsonResponse OnComplete);
}
```

타임아웃 10초, `result` 필드 판정, 실패 시 `reason` 추출 — 모두 기존 동작 그대로다.

### DataGameInstanceSubsystem 변경

```cpp
UCLASS(Config = Game)
class UDataGameInstanceSubsystem : public UGameInstanceSubsystem
{
    UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Auth")
    FString WebServerURL = TEXT("http://127.0.0.1:5000");

    UFUNCTION(BlueprintCallable, Category = "Auth")
    void RequestLogin(const FString& InID, const FString& InPW,
                      const FString& InServerIP = TEXT(""), int32 InServerPort = 0);
};
```

- `Config = Game` + `UPROPERTY(Config)` → `Config/DefaultGame.ini`에서 읽는다
- `InServerIP`가 비어 있으면 요청 본문에 넣지 않는다
- `InServerPort`가 0이면 7777로 채운다
- `ReasonToMessage`에 `server_not_found` → `"해당 서버를 찾을 수 없습니다."`, `invalid_server_key` → `"서버 등록 정보가 만료되었습니다."` 추가
- `SendJsonRequest`는 `WebApi::PostJson` 호출로 대체

### ServerRegistrySubsystem

```cpp
USTRUCT(BlueprintType)
struct FGameServerEntry
{
    UPROPERTY(BlueprintReadOnly) FString IP;
    UPROPERTY(BlueprintReadOnly) int32   Port = 0;
    UPROPERTY(BlueprintReadOnly) FString HostNickname;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRegisterResult, bool, bSuccess, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerListResult, bool, bSuccess, const TArray<FGameServerEntry>&, Servers);

UCLASS()
class UServerRegistrySubsystem : public UGameInstanceSubsystem
{
public:
    virtual void Deinitialize() override;

    UPROPERTY(BlueprintAssignable) FOnRegisterResult   OnRegisterResult;
    UPROPERTY(BlueprintAssignable) FOnServerListResult OnServerListResult;

    void RegisterServer(const FString& UserID, const FString& Passwd);
    void UnregisterServer();
    void RequestServerList();

    bool IsHosting() const { return !ServerKey.IsEmpty(); }
    FString GetRegisteredAddress() const;   // "192.168.0.15:7777"

private:
    FString ServerKey;
    FString RegisteredIP;
    int32   RegisteredPort = DefaultGamePort;
    FTimerHandle HeartbeatTimer;

    void SendHeartbeat();
    FString GetWebServerURL() const;
    static FString DetectLocalIP();

    static constexpr int32 DefaultGamePort = 7777;
    static constexpr float HeartbeatIntervalSeconds = 10.f;
};
```

### 자기 IP 알아내기

```cpp
bool bCanBind = false;
ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
TSharedPtr<FInternetAddr> Addr = Sockets->GetLocalHostAddr(*GLog, bCanBind);
const FString LocalIP = Addr.IsValid() ? Addr->ToString(false) : FString();
```

`ToString(false)`는 포트를 뺀 주소만 돌려준다.

**알려진 약점**: VMware · Hyper-V · VPN 어댑터가 있는 PC에서는 엉뚱한 주소를 고를 수 있고, 언리얼이 이를 자동 판별할 방법은 없다.

**대응은 숨기지 않고 드러내는 것이다.** 등록 직후 Title 상태 문구와 로그에 주소를 그대로 찍는다 (`192.168.0.15:7777 로 방을 열었습니다`). 틀린 주소면 방장이 즉시 알아챈다. README에 확인 방법과 대처를 적는다. 수동 덮어쓰기 입력칸은 이번 범위에 넣지 않는다.

### 하트비트

`UGameInstance::GetTimerManager()`로 10초 주기 타이머를 건다. 게임 인스턴스 소유이므로 Title → Lobby 레벨 전환에도 살아남는다.

정리 시점:
- **정상 종료**: `Deinitialize()`에서 `/server/unregister` 호출 후 타이머 해제
- **PIE 정지 · 크래시**: 요청이 나가기 전에 프로세스가 끝날 수 있다 → **TTL 30초가 처리한다**

두 번째 경우가 개발 중 자주 발생한다. `Deinitialize`만으로는 충분하지 않으며, 그래서 TTL이 있다.

## 7. 화면 흐름

### StartServer — 방 열기

**동작 변경**: 지금은 로그인 없이 바로 레벨을 연다. 방장 닉네임을 목록에 실으려면 로그인이 필요해진다.

```
1. ID/PW 입력 확인            → 비어 있으면 안내하고 중단
2. /login (server_ip 없이)    → 실패 시 사유 표시, 버튼 복구, 중단
3. DetectLocalIP()
4. /server/register           → 실패 시 사유 표시, 버튼 복구, 중단
5. 상태 문구에 등록된 주소 표시
6. 하트비트 타이머 시작
7. OpenLevel("Lobby", "Listen")
```

**등록에 실패하면 방을 열지 않는다.** 아무도 찾을 수 없는 방이 열리는 것보다 낫다.

### ConnectServer — 접속

```
1. ID/PW/IP 입력 확인
2. 입력한 IP를 ':'로 나눠 host와 port 분리 (port 없으면 7777)
3. /login {user_id, passwd, server_ip, server_port}
4. ok               → OpenLevel(host)
   invalid_login    → "ID 또는 비밀번호가 올바르지 않습니다."
   server_not_found → "해당 서버를 찾을 수 없습니다."
```

### 대기 상태 구분

`UTitleWidgetBase`는 현재 `bool bConnectPending` 하나로 Connect가 부른 로그인인지 판단한다. StartServer도 로그인을 부르게 되므로 상태가 셋이 된다.

```cpp
enum class EPendingAction : uint8 { None, Connect, StartServer };
```

### 서버 목록 화면

`BuildExtraUI()`에 "서버 목록" 버튼을 회원가입 버튼 옆에 추가한다. `ATitlePC::ShowServerListWidget()`이 `UServerListWidget`을 띄운다. 회원가입 화면(`ULoginWidget`)과 같은 방식 — 블루프린트 애셋 없이 C++로 위젯 트리를 구성하고, `TitlePC`가 열고 닫는다.

```
┌──────────────────────────────┐
│          서버 목록            │
├──────────────────────────────┤
│ 홍길동의 방  192.168.0.15:7777│
│ 김철수의 방  192.168.0.22:7777│
├──────────────────────────────┤
│      [새로고침]  [닫기]       │
└──────────────────────────────┘
```

- 열릴 때 `GET /servers`를 한 번 호출한다
- 이후에는 새로고침 버튼을 눌렀을 때만 갱신한다. 자동 폴링은 넣지 않는다
- 목록이 비면 "열려 있는 서버가 없습니다."를 표시한다
- 방을 고르면 Title의 `ServerIP` 칸에 IP를 채우고 목록을 닫는다. 접속은 사용자가 Connect를 누를 때 일어난다

**바로 접속시키지 않는 이유**: 검증이 붙은 접속 경로를 `ConnectServer()` 하나로 유지한다. 목록에서 바로 접속하게 하면 로그인 · 검증 · 이동 흐름이 두 벌이 되고, 목록 화면에서도 ID/PW를 알아야 한다.

### 접속 실패 처리

**기존 버그를 함께 잡는다.** 현재 `HandleLoginResult`는 로그인 성공 시 버튼을 잠근 채 `OpenLevel`을 부르고, 이동이 실패하면 버튼이 영영 잠긴 채로 화면이 멈춘다. 죽은 방에 접속을 시도하는 경로가 바로 이것이라, 이번 기능으로 훨씬 자주 드러난다.

`UTitleWidgetBase`에서 `GEngine->OnNetworkFailure()`를 구독해 실패 시 버튼을 되돌리고 "서버에 접속하지 못했습니다."를 띄운다.

`FOnNetworkFailure`는 동적 델리게이트가 아니므로 `AddUObject`로 붙이고 `FDelegateHandle`을 보관해 `NativeDestruct`에서 `Remove`한다. 기존 델리게이트들과 같은 `NativeConstruct`/`NativeDestruct` 짝을 유지한다.

## 8. 설정

`Config/DefaultGame.ini`:

```ini
[/Script/L20260713_Day03.DataGameInstanceSubsystem]
WebServerURL="http://127.0.0.1:5000"
```

기본값은 같은 PC에서 전부 돌리는 경우다. 다른 PC에서 붙을 때 웹 서버 PC의 IP로 바꾼다.

## 9. 알려진 한계

이 설계로 해결되지 않는 것들이며, 문서에 남겨 나중에 다시 발견하지 않도록 한다.

**검증과 접속 사이의 시간차.** `/login`이 방 존재를 확인한 직후 그 방이 죽으면 클라이언트는 여전히 죽은 방에 접속을 시도한다. 웹 서버가 게임 접속 경로에 끼어 있지 않은 구조에서는 원리적으로 없앨 수 없다. 대응은 위의 접속 실패 처리다.

**LAN IP 오탐.** 가상 어댑터가 있으면 잘못된 주소가 등록될 수 있다. 대응은 등록 주소를 화면에 드러내는 것과 README의 안내다.

**평문 HTTP.** 비밀번호가 네트워크에 그대로 흐른다. SHA-256은 서버에서만 적용된다. 등록과 로그인 모두 해당한다. 실습 범위로 수용하며, 실서비스라면 HTTPS와 세션 토큰이 필요하다.

**NAT 너머 접속 불가.** 등록되는 것은 사설 IP다. 인터넷 너머 플레이는 포트포워딩이 별도로 필요하다.

**포트 7777 고정.** 한 PC에서 방을 두 개 열 수 없다. 프로젝트에 포트 설정이 없어 상수로 둔다.

**하트비트가 게임 인스턴스에 묶여 있다.** 프로세스가 갑자기 끝나면 등록 해제 요청이 나가지 못한다. TTL이 대신 처리한다.

**하트비트 키를 잃은 채 서버가 살아 있을 수 있다.** 웹 서버가 재시작되거나 일시적인 네트워크 문제로 TTL이 지나 행이 지워지면, 호스트는 `invalid_server_key`를 받고 하트비트를 멈춘다. 그런데 리슨 서버 자체는 계속 돌고 있다 — 아무 목록에도 뜨지 않는 방이 된다. 재등록을 시도하지 않으며, 그 시점에 호스트는 이미 Lobby에 있어 알릴 화면도 없다. 로그에만 남는다.

**경기가 시작돼도 방이 목록에 남는다.** Lobby에서 `ServerTravel`로 게임 맵에 들어가도 게임 인스턴스와 하트비트는 살아남으므로, 방은 계속 "열려 있음"으로 광고된다. 진행 중인 경기에 난입을 허용할지는 이 설계가 다루지 않은 제품 결정이다.

## 10. 테스트 계획

### 웹 서버 — `Server/test_api.py` 확장

기존 방식(번호 순서, `check()` 헬퍼, 실패 누적, 1번 실패 시 중단)을 그대로 따른다.

| # | 케이스 | 기대 |
|---|---|---|
| 5 | 서버 등록 | `result=ok`, `server_key` 발급 |
| 6 | 틀린 비밀번호로 등록 | 401 `invalid_login` |
| 7 | 목록 조회 | 등록한 주소가 있고 닉네임이 일치 |
| 8 | 등록된 주소로 로그인 | `result=ok` |
| 9 | 미등록 주소로 로그인 | 404 `server_not_found` |
| 10 | 하트비트 | `result=ok` |
| 11 | 잘못된 key로 하트비트 | 404 `invalid_server_key` |
| 12 | 같은 주소 재등록 | 목록에 중복되지 않고 새 key 발급 |
| 13 | 등록 해제 | 목록에서 사라짐 |
| 14 | 해제된 주소로 로그인 | 404 `server_not_found` |
| 15 | TTL 만료 | 재등록 후 35초 대기 → 목록에서 사라짐 |

15번은 실제로 35초를 기다린다. 진행 중임을 알 수 있도록 대기 전에 안내를 출력한다.

테스트가 쓰는 IP는 실제 장비와 겹치지 않도록 문서화 예약 대역(`203.0.113.x`, RFC 5737)을 사용한다.

### 언리얼 — 수동 확인

프로젝트에 자동화 테스트 프레임이 없다. README에 절차를 넣는다.

1. PC A에서 웹 서버 실행 → PC A · B의 `DefaultGame.ini`에 A의 IP 기입
2. PC A에서 게임 실행 → ID/PW 입력 → StartServer → **상태 문구의 IP가 실제 PC A의 IP인지 확인**
3. PC B에서 게임 실행 → 서버 목록 → A의 방이 닉네임과 함께 보이는지
4. 선택 → Connect → 접속되는지
5. PC A의 게임 종료 → PC B에서 새로고침 → 30초 안에 사라지는지
6. 존재하지 않는 IP를 직접 입력 → Connect → `해당 서버를 찾을 수 없습니다`
7. PC A를 작업 관리자로 강제 종료 (행이 TTL까지 남는다) → 30초 안에 PC B에서 그 방에 Connect
   → 로그인은 성공, 접속은 실패, Title 버튼이 되돌아오고 "서버에 접속하지 못했습니다."가 뜨는지

5번이 TTL을, 6번이 검증을, 7번이 접속 실패 처리를 확인한다.

## 11. README

저장소 루트에 `README.md`를 새로 만든다. 현재 저장소에 README가 없다.

- **구성** — 웹 서버와 언리얼의 역할 분담. 웹 서버는 방 목록 관리자이지 게임 트래픽 경유지가 아니라는 점
- **웹 서버 실행** — MySQL 준비, `schema.sql` 적용, `pip install -r requirements.txt`, `python Server/app.py`
- **웹 서버 주소 바꾸기** — `Config/DefaultGame.ini`의 `WebServerURL`, `ipconfig`로 IP 확인, 같은 PC면 `127.0.0.1` 유지
- **방화벽** — 웹 서버 TCP 5000, 언리얼 리슨 서버 UDP 7777. 막히면 목록은 보이는데 접속만 안 되는 증상
- **동작 확인** — 위 7단계
- **문제 해결** — 등록 IP가 이상할 때(가상 어댑터), 방이 목록에 안 뜰 때, 죽은 방이 남아 있을 때(최대 30초)

## 12. 산출물

| 파일 | 상태 |
|---|---|
| `Server/app.py` | 수정 — 엔드포인트 4개 추가, `/login` 확장 |
| `Server/schema.sql` | 수정 — `game_servers` 테이블 |
| `Server/test_api.py` | 수정 — 케이스 11개 추가 |
| `Source/L20260713_Day03/WebApiClient.h/.cpp` | 신규 |
| `Source/L20260713_Day03/ServerRegistrySubsystem.h/.cpp` | 신규 |
| `Source/L20260713_Day03/ServerListWidget.h/.cpp` | 신규 |
| `Source/L20260713_Day03/DataGameInstanceSubsystem.h/.cpp` | 수정 |
| `Source/L20260713_Day03/Title/TitleWidgetBase.h/.cpp` | 수정 |
| `Source/L20260713_Day03/Title/TitlePC.h/.cpp` | 수정 |
| `Source/L20260713_Day03/L20260713_Day03.Build.cs` | 수정 — `"Sockets"` |
| `Config/DefaultGame.ini` | 수정 |
| `README.md` | 신규 |
