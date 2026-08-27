// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ServerRegistrySubsystem.generated.h"

/** 목록에 실리는 방 하나. */
USTRUCT(BlueprintType)
struct FGameServerEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	FString IP;

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	int32 Port = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Server")
	FString HostNickname;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnRegisterResult, bool, bSuccess, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnServerListResult, bool, bSuccess, const TArray<FGameServerEntry>&, Servers);

/**
 * 리슨 서버를 웹 서버의 방 목록에 등록하고 살아있음을 알린다.
 * 게임 인스턴스 소유라 레벨이 바뀌어도 하트비트가 이어진다.
 */
UCLASS()
class L20260713_DAY03_API UServerRegistrySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	UPROPERTY(BlueprintAssignable, Category = "Server")
	FOnRegisterResult OnRegisterResult;

	UPROPERTY(BlueprintAssignable, Category = "Server")
	FOnServerListResult OnServerListResult;

	/** 이 PC의 주소로 방을 등록한다. 성공하면 하트비트가 시작된다. */
	UFUNCTION(BlueprintCallable, Category = "Server")
	void RegisterServer(const FString& UserID, const FString& Passwd);

	UFUNCTION(BlueprintCallable, Category = "Server")
	void UnregisterServer();

	UFUNCTION(BlueprintCallable, Category = "Server")
	void RequestServerList();

	UFUNCTION(BlueprintPure, Category = "Server")
	bool IsHosting() const { return !ServerKey.IsEmpty(); }

	/** "192.168.0.15:7777". 등록 전이면 빈 문자열. */
	UFUNCTION(BlueprintPure, Category = "Server")
	FString GetRegisteredAddress() const;

	static constexpr int32 DefaultGamePort = 7777;

private:
	void SendHeartbeat();
	void StopHeartbeat();
	FString GetWebServerURL() const;

	/** 로컬 어댑터 주소. 알아내지 못하면 빈 문자열. */
	static FString DetectLocalIP();

	static constexpr float HeartbeatIntervalSeconds = 10.f;

	/** 등록 요청 하나가 끝나기 전에 다음 요청이 나가는 것을 막는다. */
	bool bRegisterInFlight = false;

	FString ServerKey;
	FString RegisteredIP;
	int32 RegisteredPort = DefaultGamePort;
	FTimerHandle HeartbeatTimer;
};
