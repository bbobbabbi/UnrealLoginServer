# 로그인 / 회원가입 설계

작성일: 2026-08-26
대상 프로젝트: `L20260713_Day03` (Unreal Engine 5.8) + Python 웹 서버

## 1. 목표

언리얼 클라이언트가 Python 웹 서버를 통해 MySQL에 회원 정보를 저장하고 인증한다.

- 회원가입: ID / 비밀번호 / 닉네임을 등록한다.
- 로그인: ID / 비밀번호를 검증하고 닉네임과 레벨을 받아온다.

`docs/todo.md.txt`의 요구사항을 그대로 따른다.

## 2. 아키텍처

```
[UE Client] --HTTP/JSON--> [Python Flask :5000] --pymysql--> [MySQL: logindata]
   C++ 전용                   /signup, /login                 users 테이블
```

`docs/server.png`의 방화벽 2개가 뜻하는 불변식:

**언리얼 클라이언트는 MySQL에 직접 접근하지 않는다.** DB 접속 정보와 SQL은 Flask 서버 안에만
존재한다. 클라이언트가 아는 것은 HTTP 엔드포인트와 JSON 스키마뿐이다.

이 불변식 때문에 클라이언트에는 MySQL 드라이버도, DB 자격증명도 들어가지 않는다.

## 3. DB 스키마

`docs/table.png`의 컬럼 구성을 따른다. `Server/schema.sql`:

```sql
CREATE DATABASE IF NOT EXISTS logindata
  DEFAULT CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;

USE logindata;

CREATE TABLE IF NOT EXISTS users (
  idx      INT AUTO_INCREMENT PRIMARY KEY,
  user_id  VARCHAR(32) NOT NULL UNIQUE,
  passwd   CHAR(64)    NOT NULL,
  nickname VARCHAR(32) NOT NULL,
  level    INT         NOT NULL DEFAULT 1
);
```

설계 근거:

- `user_id UNIQUE` — 중복 가입 방어의 최종 방어선. 애플리케이션의 사전 조회만으로는 동시 요청
  경합을 막을 수 없으므로 DB 제약이 필요하다.
- `passwd CHAR(64)` — SHA-256 16진 해시가 정확히 64자다. 평문을 저장하지 않는다.
- `utf8mb4` — 닉네임에 한글/이모지가 들어갈 수 있다.

빈 테이블을 전제한다. 기존 평문 비밀번호 데이터가 있다면 해시와 맞지 않아 로그인이 실패한다.

## 4. API 계약

두 엔드포인트가 동일한 응답 형태를 쓴다. 클라이언트의 JSON 파싱 경로를 하나로 유지하기 위한
선택이다.

### POST /signup

요청:
```json
{ "user_id": "hong", "passwd": "pw1234", "nickname": "홍길동" }
```

응답:
```json
200 { "result": "ok" }
400 { "result": "fail", "reason": "bad_request" }
409 { "result": "fail", "reason": "duplicate_id" }
500 { "result": "fail", "reason": "server_error" }
```

### POST /login

요청:
```json
{ "user_id": "hong", "passwd": "pw1234" }
```

응답:
```json
200 { "result": "ok", "nickname": "홍길동", "level": 1 }
401 { "result": "fail", "reason": "invalid_login" }
400 { "result": "fail", "reason": "bad_request" }
500 { "result": "fail", "reason": "server_error" }
```

`invalid_login`은 "없는 ID"와 "틀린 비밀번호"를 구분하지 않는다. 계정 존재 여부가 새어나가지
않게 하기 위한 의도적 선택이다.

### reason 코드 → 사용자 메시지 매핑 (클라이언트가 담당)

| reason | 표시 메시지 |
|---|---|
| `duplicate_id` | 이미 사용 중인 ID입니다. |
| `invalid_login` | ID 또는 비밀번호가 올바르지 않습니다. |
| `bad_request` | 입력값을 확인해 주세요. |
| `server_error` | 서버 오류가 발생했습니다. |
| `connection_failed` | 서버에 연결할 수 없습니다. |

`connection_failed`는 서버가 보내는 값이 아니다. HTTP 요청 자체가 실패했을 때 클라이언트가
스스로 만들어 쓰는 사유 코드다.

## 5. 서버 구현

파일 구성:

```
Server/
  app.py            # Flask 앱, DB 헬퍼, 라우트 2개
  schema.sql        # 위 3장의 DDL
  requirements.txt  # flask, pymysql, requests
  test_api.py       # 검증 스크립트
```

### 접속 설정 (`app.py` 상단 상수)

```python
DB_HOST = "localhost"
DB_PORT = 3306
DB_USER = "root"
DB_PASSWORD = "1234567890"
DB_NAME = "logindata"
DB_CHARSET = "utf8mb4"

SERVER_HOST = "0.0.0.0"
SERVER_PORT = 5000
```

`DB_CHARSET`을 빠뜨리면 pymysql이 기본 latin1로 접속해 한글 닉네임이 깨진 채 저장된다.
테이블이 utf8mb4여도 커넥션 charset이 다르면 소용없다.

`0.0.0.0` 바인딩은 같은 네트워크의 다른 PC에서 접속할 수 있게 하기 위한 것이다. 로컬만
쓴다면 `127.0.0.1`로 바꿔도 된다.

자격증명이 소스에 그대로 들어간다. 로컬 실습 범위에서는 허용하지만, 외부에 공개되는
저장소로 옮길 때는 환경변수로 분리해야 한다.

### 구현 규칙

- 모든 쿼리는 파라미터 바인딩(`%s`)을 쓴다. 문자열 포매팅으로 SQL을 만들지 않는다.
- 비밀번호는 `hashlib.sha256(passwd.encode("utf-8")).hexdigest()`로 해싱해 저장/비교한다.
- 커넥션은 요청마다 열고 닫는다. 커넥션 풀은 이 규모에서 불필요하다.
- `pymysql.connect(..., charset=DB_CHARSET)`로 커넥션 인코딩을 명시한다.
- 응답은 `app.json.ensure_ascii = False`로 설정해 한글을 그대로 내보낸다. 이스케이프된
  `\uXXXX`도 유효한 JSON이라 클라이언트 파싱에는 지장이 없지만, 서버 로그를 읽을 수 있어야 한다.
- 라우트 전체를 `try/except`로 감싸고 예외는 `server_error`(500)로 변환한다. 예외 내용은
  서버 콘솔에만 남기고 응답 본문에 노출하지 않는다.

### /signup 처리 순서

1. `user_id`, `passwd`, `nickname`이 모두 있고 비어있지 않은지 확인 → 없으면 `bad_request`.
2. `INSERT INTO users (user_id, passwd, nickname, level) VALUES (%s, %s, %s, 1)` 실행.
3. `pymysql.err.IntegrityError` 발생 시 `duplicate_id`(409).

사전 `SELECT`로 중복을 미리 확인하지 않는다. `UNIQUE` 제약과 예외 처리만으로 충분하고,
동시 요청에도 안전하다.

### /login 처리 순서

1. `user_id`, `passwd` 존재 확인 → 없으면 `bad_request`.
2. `SELECT nickname, level FROM users WHERE user_id = %s AND passwd = %s`.
3. 결과 없음 → `invalid_login`(401). 있으면 `nickname`, `level`을 담아 200.

## 6. 언리얼 클라이언트 구현

### 6.1 `L20260713_Day03.Build.cs`

`PublicDependencyModuleNames`에 `"HTTP"`와 `"Json"`을 추가한다.

`JsonUtilities`는 넣지 않는다. USTRUCT와 JSON을 자동 변환할 때 필요한 모듈인데, 이 구현은
`FJsonObject`를 직접 다루므로 쓰이지 않는다.

### 6.2 `UDataGameInstanceSubsystem` 확장

이미 `UserID` / `Password` / `ServerIP`를 소유한 계층이므로 인증 기능의 주인으로 적절하다.
별도 인증 서브시스템을 만들면 위젯이 두 서브시스템을 조회해야 하고, 로그인 결과를 저장할
곳과 요청을 보내는 곳이 갈라진다.

추가할 멤버:

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAuthResult, bool, bSuccess, const FString&, Message);

// 상태
FString WebServerURL = TEXT("http://127.0.0.1:5000");
FString Nickname;
int32   Level = 0;
bool    bIsLoggedIn = false;
bool    bRequestInFlight = false;

// 결과 통지
UPROPERTY(BlueprintAssignable) FOnAuthResult OnLoginResult;
UPROPERTY(BlueprintAssignable) FOnAuthResult OnSignupResult;

// 요청
UFUNCTION(BlueprintCallable) void RequestLogin(const FString& InID, const FString& InPW);
UFUNCTION(BlueprintCallable) void RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname);
```

private 헬퍼 하나가 HTTP 전송과 응답 파싱을 전담한다:

```cpp
void SendJsonRequest(
    const FString& Endpoint,
    const TSharedRef<FJsonObject>& Body,
    TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)> OnComplete);
```

`RequestLogin` / `RequestSignup`은 각자 람다로 결과를 처리한다. 기존 코드베이스가 이미
람다와 델리게이트를 쓰고 있어 결이 맞는다.

`SendJsonRequest`의 책임:

- `Content-Type: application/json; charset=utf-8` 헤더 설정, POST, 본문 직렬화.
  본문은 `SetContentAsString`으로 넣는다. 이 함수가 FString을 UTF-8로 변환하므로 한글
  닉네임이 그대로 전달된다.
- `SetTimeout(10.f)` — 서버가 응답하지 않을 때 요청이 무한정 매달리지 않게 한다. 타임아웃도
  `bConnectedSuccessfully == false`로 콜백에 들어온다.
- 응답 도착 시 `bConnectedSuccessfully`가 false면 `FailReason = "connection_failed"`.
- 본문을 JSON으로 파싱하고 `result` 필드를 확인. `"ok"`면 `bOk = true`, 아니면 `reason`을
  `FailReason`으로 전달. 파싱 실패도 `"server_error"`로 처리한다.

`RequestLogin` 성공 시: `Nickname`, `Level`, `UserID`를 채우고 `bIsLoggedIn = true`로 설정한
**뒤에** `OnLoginResult.Broadcast(true, ...)`를 호출한다. 구독자가 브로드캐스트 시점에 이미
갱신된 상태를 볼 수 있어야 한다.

`bRequestInFlight`는 요청 중복 전송을 막는다. 요청 시작 시 true, 콜백 진입 시 false.
이미 true면 새 요청을 무시한다.

`WebServerURL`은 코드에 기본값으로 박아둔다. 다른 PC의 서버에 붙어야 한다면 이 값을 직접
고쳐야 한다. `UTitleWidgetBase`의 `ServerIP` 입력창은 언리얼 게임 서버(레벨 Join) 주소이지
로그인 서버 주소가 아니므로 재사용하지 않는다.

### 6.3 `ULoginWidget` (신규, C++ 전용)

`Source/L20260713_Day03/Title/LoginWidget.h` / `.cpp`.

블루프린트 애셋 없이 `RebuildWidget()`에서 위젯 트리를 코드로 구성한다:

```cpp
TSharedRef<SWidget> ULoginWidget::RebuildWidget()
{
    if (!WidgetTree->RootWidget)
    {
        UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>(
            UVerticalBox::StaticClass(), TEXT("RootBox"));
        WidgetTree->RootWidget = Root;
        // 자식 위젯 구성
    }
    return Super::RebuildWidget();
}
```

구성 요소 (위에서 아래로):

| 위젯 | 타입 | 비고 |
|---|---|---|
| `HeaderText` | `UTextBlock` | "LOGIN" |
| `IDInput` | `UEditableTextBox` | HintText "ID" |
| `PWInput` | `UEditableTextBox` | HintText "Password", `IsPassword = true` |
| `NicknameInput` | `UEditableTextBox` | HintText "Nickname (회원가입 시에만)" |
| `LoginButton` | `UButton` + 자식 `UTextBlock` | "로그인" |
| `SignupButton` | `UButton` + 자식 `UTextBlock` | "회원가입" |
| `ResultText` | `UTextBlock` | 성공/실패 메시지 |

각 슬롯은 `UVerticalBoxSlot`으로 받아 `HorizontalAlignment = HAlign_Center`와 패딩을
지정한다. 스타일은 엔진 기본값을 쓴다.

`NativeConstruct()`에서:

- 버튼의 `OnClicked`에 `OnLoginClicked` / `OnSignupClicked`를 바인딩한다.
- 서브시스템의 `OnLoginResult` / `OnSignupResult`에 `HandleLoginResult` /
  `HandleSignupResult`를 바인딩한다.

`NativeDestruct()`에서 서브시스템 델리게이트 바인딩을 해제한다. 위젯이 제거된 뒤 브로드캐스트가
와도 안전해야 한다.

클라이언트측 입력 검증 — 서버 왕복 없이 즉시 처리한다:

- 로그인: ID 또는 PW가 비어 있으면 "ID와 비밀번호를 입력하세요."
- 회원가입: 위 조건 + 닉네임이 비어 있으면 "닉네임을 입력하세요."

요청 진행 중 표시 — 요청을 보내는 순간 두 버튼을 `SetIsEnabled(false)`로 바꾸고 `ResultText`에
"요청 중..."을 표시한다. 결과 핸들러에서 되돌린다. 서브시스템의 `bRequestInFlight`는 중복
전송을 막는 실제 방어선이고, 이쪽은 사용자에게 상태를 보여주기 위한 것이다. 둘 다 필요하다.

`HandleSignupResult(true, ...)` 시에는 화면을 전환하지 않는다. "회원가입 완료. 로그인하세요."를
표시하고 그대로 로그인 화면에 머문다.

### 6.4 `ATitlePC` 변경

현재 `BeginPlay`가 곧바로 `WBP_Title`을 만든다. 이를 두 단계로 나눈다:

```
BeginPlay
  ├─ ULoginWidget 생성 → AddToViewport
  ├─ Subsystem->OnLoginResult 구독
  └─ bShowMouseCursor / FInputModeUIOnly (기존 동작 유지)

로그인 성공 통지 수신
  ├─ LoginWidget->RemoveFromParent()
  └─ ShowTitleWidget()   // 기존 WBP_Title 생성 코드를 이 함수로 이동

EndPlay
  └─ Subsystem->OnLoginResult 구독 해제
```

로그인 위젯 생성은 블루프린트 애셋 경로를 쓰지 않는다:

```cpp
LoginWidgetInstance = CreateWidget<ULoginWidget>(this, ULoginWidget::StaticClass());
```

기존 `WBP_Title` 생성 코드(`FSoftClassPath` + `TryLoadClass`)는 `ShowTitleWidget()`으로
그대로 옮기기만 한다.

`EndPlay`에서의 구독 해제가 필요한 이유: `UDataGameInstanceSubsystem`은 GameInstance 수명이라
레벨을 이동해도 살아있지만 `ATitlePC`는 파괴된다. 해제하지 않으면 죽은 객체를 가리키는 바인딩이
서브시스템에 남는다. 언리얼의 dynamic 델리게이트는 약참조라 즉시 크래시하지는 않지만, 레벨을
왕복하면 바인딩이 중복 누적된다.

`ULoginWidget`과 `ATitlePC`가 둘 다 `OnLoginResult`를 구독한다. 위젯은 메시지 표시를,
컨트롤러는 화면 전환을 담당한다. 멀티캐스트 델리게이트이므로 중간 전달자가 필요 없다.

### 6.5 `UTitleWidgetBase` — 변경 없음

로그인하지 않으면 Title 화면에 도달하지 못하므로, 기존 `StartServerButton` /
`ConnectServerButton`을 비활성화하는 로직이 필요하지 않다. 이 파일은 건드리지 않는다.

## 7. 화면 흐름

```
게임 시작
   ↓
[로그인 화면 - ULoginWidget]
   ├─ 회원가입 → POST /signup → 성공: 메시지 표시, 화면 유지
   │                          → 실패: 사유 메시지 표시
   └─ 로그인   → POST /login  → 실패: 사유 메시지 표시
                              → 성공: 서브시스템에 nickname/level 저장
                                       ↓
[기존 Title 화면 - WBP_Title]
   ├─ StartServer  → Lobby 레벨 (Listen)
   └─ ConnectServer → 입력한 IP로 Join
```

`Nickname`과 `Level`은 `UDataGameInstanceSubsystem`에 남아 있으므로 이후 로비에서 그대로
읽어 쓸 수 있다.

## 8. 에러 처리

| 상황 | 처리 |
|---|---|
| 서버 미기동 / 네트워크 단절 | `bConnectedSuccessfully == false` → "서버에 연결할 수 없습니다." |
| 서버 응답 지연 | `SetTimeout(10.f)` 초과 시 연결 실패와 같은 경로로 처리 |
| 레벨 이동 후 서브시스템에 죽은 바인딩 잔존 | `ATitlePC::EndPlay`에서 구독 해제 |
| 응답이 JSON이 아님 | 파싱 실패 → `server_error` 취급 |
| MySQL 미기동 | 서버가 500 `server_error` 반환 |
| 요청 중 버튼 재클릭 | `bRequestInFlight`로 무시 |
| 입력값 누락 | 클라이언트에서 즉시 차단, 요청 보내지 않음 |
| 위젯 제거 후 응답 도착 | `NativeDestruct`에서 델리게이트 해제 |

## 9. 사전 준비 및 실행 순서

### 확인된 환경 (2026-08-26 기준)

| 항목 | 상태 |
|---|---|
| Python | 3.14.5 설치됨 |
| Flask / pymysql | **미설치** — 설치 필요 |
| MySQL 서버 | 3306 LISTENING (실행 중) |
| `mysql` CLI | **PATH에 없음** |
| 포트 5000 | 사용 가능 |

### 1회성 준비

1. 패키지 설치:
   ```
   python -m pip install -r Server/requirements.txt
   ```

2. 스키마 적용 — `mysql` CLI가 PATH에 없으므로 둘 중 하나를 쓴다:
   - **MySQL Workbench에서 `Server/schema.sql`을 열어 실행** (권장. `docs/table.png`가
     Workbench 화면이므로 이미 설치되어 있다.)
   - 또는 `mysql.exe`의 전체 경로를 지정:
     `"C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql.exe" -u root -p < Server\schema.sql`

3. `.gitignore`에 `__pycache__/` 한 줄 추가. Python 캐시가 커밋되지 않게 한다.

### 매번 실행 순서

1. MySQL 서버가 떠 있는지 확인한다.
2. Flask 서버를 띄운다: `python Server/app.py`
   콘솔에 `Running on http://0.0.0.0:5000`이 나오면 정상이다.
3. 언리얼 에디터에서 PIE를 실행한다.

Flask가 먼저 떠 있어야 로그인이 성공한다. 서버 없이 실행하면 "서버에 연결할 수 없습니다."가
표시되는데, 이는 8장의 에러 처리가 의도한 동작이며 크래시가 아니다.

## 10. 검증 기준

### 서버

`Server/test_api.py` — 기동된 서버에 `requests`로 실제 HTTP 호출을 보낸다.
`python test_api.py`로 실행하며, 4개 케이스가 모두 통과하면 성공을 출력한다.

1. 신규 ID 회원가입 → 200 `result == "ok"`
2. 같은 ID로 재가입 → 409 `reason == "duplicate_id"`
3. 올바른 비밀번호로 로그인 → 200, `nickname`이 가입 시 값과 일치, `level == 1`
4. 틀린 비밀번호로 로그인 → 401 `reason == "invalid_login"`

**케이스는 순서대로 실행해야 한다.** 2·3·4번은 1번이 만든 계정을 전제한다. 1번이 실패하면
나머지를 실행하지 않고 즉시 중단한다.

테스트 ID에는 타임스탬프 접미사를 붙여 재실행 시 충돌을 피한다. 테스트 행은 DB에 남는다.
`requests`도 `requirements.txt`에 포함한다.

닉네임에는 한글(`"테스트닉"`)을 넣어 인코딩 경로를 함께 검증한다. 3번에서 돌아온 `nickname`이
글자 그대로 일치해야 한다.

추가 수동 확인: MySQL에서 `SELECT * FROM users`로 `passwd`가 64자 해시인지, 닉네임 한글이
깨지지 않았는지 확인한다.

### 언리얼

1. 컴파일 성공.
2. 에디터 PIE 실행 → 로그인 화면이 뜬다.
3. 회원가입 → 성공 메시지 → MySQL에 행이 생긴 것을 확인.
4. 로그인 → Title 화면으로 전환.
5. 서버를 끈 상태로 로그인 → "서버에 연결할 수 없습니다." 표시, 크래시 없음.

## 11. 범위 밖

이번 작업에 포함하지 않는다:

- 세션 토큰 / JWT — 로그인 성공 여부만 클라이언트가 기억한다.
- 로그아웃, 비밀번호 변경, 회원 탈퇴.
- HTTPS — 로컬 평문 HTTP를 쓴다.
- 중복 로그인 방지, 계정 잠금, 요청 속도 제한.
- `level` 값의 변경 — 가입 시 1로 고정하고 읽기만 한다.
- UI 디자인 — 엔진 기본 스타일을 쓴다. 나중에 `ULoginWidget`을 부모로 하는 WBP를 만들면
  C++ 수정 없이 외형을 교체할 수 있다.
