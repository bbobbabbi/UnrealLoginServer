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
UCLASS()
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

	/** 로그인 웹 서버 주소. 게임 서버(ServerIP)와는 다른 것이다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Auth")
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

	UFUNCTION(BlueprintCallable, Category = "Auth")
	void RequestSignup(const FString& InID, const FString& InPW, const FString& InNickname);

private:
	/** 요청 하나가 끝나기 전에 다음 요청이 나가는 것을 막는다. */
	bool bRequestInFlight = false;

	void SendJsonRequest(
		const FString& Endpoint,
		const TSharedRef<FJsonObject>& Body,
		TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)> OnComplete);

	static FString ReasonToMessage(const FString& Reason);
};
