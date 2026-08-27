// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DataGameInstanceSubsystem.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnAuthResult, bool, bSuccess, const FString&, Message);

/**
 *
 */
UCLASS(Config = Game)
class L20260713_DAY03_API UDataGameInstanceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	virtual void Deinitialize() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString UserID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString Password;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Data")
	FString ServerIP;

	/** 로그인 웹 서버 주소. 게임 서버(ServerIP)와는 다른 것이다. Config/DefaultGame.ini에서 바꾼다. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadWrite, Category = "Auth")
	FString WebServerURL = TEXT("http://127.0.0.1:5000");

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	FString Nickname;

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	int32 Level = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Auth")
	bool bIsLoggedIn = false;

	UPROPERTY(BlueprintAssignable, Category = "Auth")
	FOnAuthResult OnLoginResult;

	UPROPERTY(BlueprintAssignable, Category = "Auth")
	FOnAuthResult OnSignupResult;

	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestLogin(const FString& InID, const FString& InPW);

	/** 접속 대상 서버가 등록돼 있는지도 함께 확인한다. */
	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestLoginForServer(const FString& InID, const FString& InPW,
		const FString& InServerIP, int32 InServerPort);

	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname);

	/** 실패 사유를 화면에 띄울 한국어 문구로 바꾼다. 레지스트리도 같은 표를 쓴다. */
	static FString ReasonToMessage(const FString& Reason);

private:
	/** 요청 하나가 끝나기 전에 다음 요청이 나가는 것을 막는다. */
	bool bRequestInFlight = false;

	void SendLoginRequest(const FString& InID, const FString& InPW,
		const FString& InServerIP, int32 InServerPort);
};
