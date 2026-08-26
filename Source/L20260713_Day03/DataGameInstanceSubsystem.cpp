// Fill out your copyright notice in the Description page of Project Settings.


#include "DataGameInstanceSubsystem.h"

#include "HttpModule.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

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
	return TEXT("서버 오류가 발생했습니다.");
}

void UDataGameInstanceSubsystem::SendJsonRequest(
	const FString& Endpoint,
	const TSharedRef<FJsonObject>& Body,
	TFunction<void(bool, const TSharedPtr<FJsonObject>&, const FString&)> OnComplete)
{
	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Body, Writer);

	const FString Url = WebServerURL + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[Auth] POST %s"), *Url);

	const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
	Request->SetTimeout(10.f);
	Request->SetContentAsString(Payload);

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			if (!bConnectedSuccessfully || !Response.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("[Auth] 연결 실패"));
				OnComplete(false, nullptr, TEXT("connection_failed"));
				return;
			}

			const FString Content = Response->GetContentAsString();
			UE_LOG(LogTemp, Log, TEXT("[Auth] %d %s"), Response->GetResponseCode(), *Content);

			TSharedPtr<FJsonObject> Json;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Content);
			if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
			{
				OnComplete(false, nullptr, TEXT("server_error"));
				return;
			}

			FString Result;
			Json->TryGetStringField(TEXT("result"), Result);
			if (Result == TEXT("ok"))
			{
				OnComplete(true, Json, FString());
				return;
			}

			FString Reason;
			Json->TryGetStringField(TEXT("reason"), Reason);
			OnComplete(false, Json, Reason.IsEmpty() ? TEXT("server_error") : Reason);
		});

	Request->ProcessRequest();
}

void UDataGameInstanceSubsystem::RequestLogin(const FString& InID, const FString& InPW)
{
	if (bRequestInFlight)
	{
		return;
	}
	bRequestInFlight = true;

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), InID);
	Body->SetStringField(TEXT("passwd"), InPW);

	SendJsonRequest(TEXT("/login"), Body,
		[this, InID](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			bRequestInFlight = false;

			if (!bOk)
			{
				OnLoginResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			// 브로드캐스트 전에 상태를 먼저 채운다. 구독자가 갱신된 값을 봐야 한다.
			UserID = InID;
			Json->TryGetStringField(TEXT("nickname"), Nickname);
			Json->TryGetNumberField(TEXT("level"), Level);
			bIsLoggedIn = true;

			UE_LOG(LogTemp, Log, TEXT("[Auth] 로그인 성공 %s Lv.%d"), *Nickname, Level);
			OnLoginResult.Broadcast(true, FString::Printf(TEXT("%s님 환영합니다."), *Nickname));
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

	SendJsonRequest(TEXT("/signup"), Body,
		[this](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			bRequestInFlight = false;

			if (!bOk)
			{
				OnSignupResult.Broadcast(false, ReasonToMessage(FailReason));
				return;
			}

			UE_LOG(LogTemp, Log, TEXT("[Auth] 회원가입 성공"));
			OnSignupResult.Broadcast(true, TEXT("회원가입 완료. 로그인하세요."));
		});
}
