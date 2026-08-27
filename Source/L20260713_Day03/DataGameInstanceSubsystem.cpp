// Fill out your copyright notice in the Description page of Project Settings.


#include "DataGameInstanceSubsystem.h"

#include "Dom/JsonObject.h"

#include "WebApiClient.h"

void UDataGameInstanceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
}

void UDataGameInstanceSubsystem::Deinitialize()
{
}

FString UDataGameInstanceSubsystem::ReasonToMessage(const FString& Reason)
{
	if (Reason == TEXT("duplicate_id"))
	{
		return TEXT("이미 사용 중인 ID입니다.");
	}
	if (Reason == TEXT("invalid_login"))
	{
		return TEXT("ID 또는 비밀번호가 올바르지 않습니다.");
	}
	if (Reason == TEXT("bad_request"))
	{
		return TEXT("입력값을 확인해 주세요.");
	}
	if (Reason == TEXT("connection_failed"))
	{
		return TEXT("서버에 연결할 수 없습니다.");
	}
	if (Reason == TEXT("server_not_found"))
	{
		return TEXT("해당 서버를 찾을 수 없습니다.");
	}
	if (Reason == TEXT("invalid_server_key"))
	{
		return TEXT("서버 등록 정보가 만료되었습니다.");
	}
	if (Reason == TEXT("address_taken"))
	{
		return TEXT("이미 다른 사용자가 연 방의 주소입니다.");
	}
	return TEXT("서버 오류가 발생했습니다.");
}

void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)
{
	SendLoginRequest(InID, InPW, FString(), 0);
}

void UDataGameInstanceSubsystem::RequestLoginForServer(
	const FString& InID, const FString& InPW,
	const FString& InServerIP, int32 InServerPort)
{
	SendLoginRequest(InID, InPW, InServerIP, InServerPort);
}

void UDataGameInstanceSubsystem::SendLoginRequest(
	const FString& InID, const FString& InPW,
	const FString& InServerIP, int32 InServerPort)
{
	if (bRequestInFlight)
	{
		// 호출자가 결과를 기다린다. 조용히 돌아가면 화면이 잠긴 채로 남는다.
		OnLoginResult.Broadcast(false, TEXT("이전 요청을 처리 중입니다."));
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);

	// 주소가 비어 있으면 아예 넣지 않는다. 서버 쪽에서 선택 항목으로 다룬다.
	if (!InServerIP.IsEmpty())
	{
		Body->SetStringField(TEXT("server_ip"), InServerIP);
		Body->SetNumberField(TEXT("server_port"), InServerPort > 0 ? InServerPort : 7777);
	}

	// 응답이 늦는 동안 PIE가 멈추면 서브시스템은 사라지지만 요청은 살아남는다. 약한 참조로 잡는다.
	TWeakObjectPtr<UDataGameInstanceSubsystem> WeakThis(this);

	WebApi::PostJson(WebServerURL, TEXT("/login"), Body,
		[WeakThis, InID](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			UDataGameInstanceSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bRequestInFlight = false;

			if (!bOk)
			{
				Self->OnLoginResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			// 브로드캐스트 전에 상태를 먼저 채운다. 구독자가 갱신된 값을 봐야 한다.
			Self->UserID = InID;
			Json->TryGetStringField(TEXT("nickname"), Self->Nickname);
			Json->TryGetNumberField(TEXT("level"), Self->Level);
			Self->bIsLoggedIn = true;

			UE_LOG(LogTemp, Log, TEXT("[Auth] 로그인 성공 %s Lv.%d"), *Self->Nickname, Self->Level);
			Self->OnLoginResult.Broadcast(true, FString::Printf(TEXT("%s님 환영합니다."), *Self->Nickname));
		});
}

void UDataGameInstanceSubsystem::RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname)
{
	if (bRequestInFlight)
	{
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);
	Body->SetStringField(TEXT("nickname"), InNickname);

	TWeakObjectPtr<UDataGameInstanceSubsystem> WeakThis(this);

	WebApi::PostJson(WebServerURL, TEXT("/signup"), Body,
		[WeakThis](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			UDataGameInstanceSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bRequestInFlight = false;

			if (!bOk)
			{
				Self->OnSignupResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			UE_LOG(LogTemp, Log, TEXT("[Auth] 회원가입 성공"));
			Self->OnSignupResult.Broadcast(true, TEXT("회원가입 완료. ID와 비밀번호를 넣고 Connect를 누르세요."));
		});
}
