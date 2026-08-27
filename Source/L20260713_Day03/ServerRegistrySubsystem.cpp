// Fill out your copyright notice in the Description page of Project Settings.


#include "ServerRegistrySubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "TimerManager.h"

#include "DataGameInstanceSubsystem.h"
#include "WebApiClient.h"

void UServerRegistrySubsystem::Deinitialize()
{
	// 정상 종료면 즉시 목록에서 빠진다. 크래시나 PIE 강제 정지는
	// 요청이 나가기 전에 끝날 수 있고, 그때는 서버의 TTL이 정리한다.
	UnregisterServer();

	Super::Deinitialize();
}

FString UServerRegistrySubsystem::GetWebServerURL() const
{
	const UGameInstance* GI = GetGameInstance();
	const UDataGameInstanceSubsystem* Auth = GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
	return Auth ? Auth->WebServerURL : FString();
}

FString UServerRegistrySubsystem::DetectLocalIP()
{
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets)
	{
		return FString();
	}

	bool bCanBind = false;
	const TSharedPtr<FInternetAddr> Addr = Sockets->GetLocalHostAddr(*GLog, bCanBind);
	if (!Addr.IsValid() || !Addr->IsValid())
	{
		return FString();
	}

	// false = 포트를 뺀 주소만.
	return Addr->ToString(false);
}

FString UServerRegistrySubsystem::GetRegisteredAddress() const
{
	if (RegisteredIP.IsEmpty())
	{
		return FString();
	}

	return FString::Printf(TEXT("%s:%d"), *RegisteredIP, RegisteredPort);
}

void UServerRegistrySubsystem::RegisterServer(const FString& UserID, const FString& Passwd)
{
	// 이미 열었거나 요청이 나가 있으면 무시한다. 두 번 등록되면 먼저 도착한 쪽이
	// 하트비트를 받지 못한 채 남아 TTL로 사라진다.
	if (bRegisterInFlight || IsHosting())
	{
		// 호출자가 결과를 기다린다. 조용히 돌아가면 화면이 잠긴 채로 남는다.
		OnRegisterResult.Broadcast(false, TEXT("이미 방을 열었거나 등록 중입니다."));
		return;
	}

	const FString BaseUrl = GetWebServerURL();
	if (BaseUrl.IsEmpty())
	{
		OnRegisterResult.Broadcast(false, TEXT("서버 오류가 발생했습니다."));
		return;
	}

	const FString LocalIP = DetectLocalIP();
	if (LocalIP.IsEmpty())
	{
		OnRegisterResult.Broadcast(false, TEXT("이 PC의 IP를 알아내지 못했습니다."));
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("user_id"), UserID);
	Body->SetStringField(TEXT("passwd"), Passwd);
	Body->SetStringField(TEXT("ip"), LocalIP);
	Body->SetNumberField(TEXT("port"), DefaultGamePort);

	bRegisterInFlight = true;

	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::PostJson(BaseUrl, TEXT("/server/register"), Body,
		[WeakThis, LocalIP](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)
		{
			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bRegisterInFlight = false;

			if (!bOk)
			{
				Self->OnRegisterResult.Broadcast(
					false, UDataGameInstanceSubsystem::ReasonToMessage(FailReason));
				return;
			}

			FString NewKey;
			if (!Json->TryGetStringField(TEXT("server_key"), NewKey) || NewKey.IsEmpty())
			{
				UE_LOG(LogTemp, Warning, TEXT("[Registry] 등록 응답에 server_key가 없다."));
				Self->OnRegisterResult.Broadcast(false, TEXT("서버 오류가 발생했습니다."));
				return;
			}

			Self->ServerKey = NewKey;
			Self->RegisteredIP = LocalIP;
			Self->RegisteredPort = DefaultGamePort;

			if (UGameInstance* GI = Self->GetGameInstance())
			{
				GI->GetTimerManager().SetTimer(
					Self->HeartbeatTimer, Self,
					&UServerRegistrySubsystem::SendHeartbeat,
					HeartbeatIntervalSeconds, true);
			}

			const FString Address = Self->GetRegisteredAddress();
			UE_LOG(LogTemp, Log, TEXT("[Registry] 등록 완료 %s"), *Address);

			// 잘못된 어댑터가 잡혔다면 방장이 이 문구를 보고 바로 알아채야 한다.
			Self->OnRegisterResult.Broadcast(
				true, FString::Printf(TEXT("%s 로 방을 열었습니다."), *Address));
		});
}

void UServerRegistrySubsystem::SendHeartbeat()
{
	if (ServerKey.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("server_key"), ServerKey);

	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::PostJson(GetWebServerURL(), TEXT("/server/heartbeat"), Body,
		[WeakThis](bool bOk, const TSharedPtr<FJsonObject>&, const FString& FailReason)
		{
			if (bOk)
			{
				return;
			}

			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			// 등록이 이미 사라졌으면 계속 두드려도 살아나지 않는다.
			if (FailReason == TEXT("invalid_server_key"))
			{
				UE_LOG(LogTemp, Warning, TEXT("[Registry] 등록이 만료되어 하트비트를 멈춘다."));
				Self->StopHeartbeat();
				Self->ServerKey.Empty();
				Self->RegisteredIP.Empty();
			}
		});
}

void UServerRegistrySubsystem::StopHeartbeat()
{
	if (UGameInstance* GI = GetGameInstance())
	{
		GI->GetTimerManager().ClearTimer(HeartbeatTimer);
	}
}

void UServerRegistrySubsystem::UnregisterServer()
{
	if (ServerKey.IsEmpty())
	{
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("server_key"), ServerKey);

	StopHeartbeat();

	// 종료 중일 수 있으므로 결과를 기다리지 않는다.
	WebApi::PostJson(GetWebServerURL(), TEXT("/server/unregister"), Body,
		[](bool, const TSharedPtr<FJsonObject>&, const FString&) {});

	ServerKey.Empty();
	RegisteredIP.Empty();
}

void UServerRegistrySubsystem::RequestServerList()
{
	TWeakObjectPtr<UServerRegistrySubsystem> WeakThis(this);

	WebApi::Get(GetWebServerURL(), TEXT("/servers"),
		[WeakThis](bool bOk, const TSharedPtr<FJsonObject>& Json, const FString&)
		{
			UServerRegistrySubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}

			TArray<FGameServerEntry> Entries;

			if (!bOk)
			{
				Self->OnServerListResult.Broadcast(false, Entries);
				return;
			}

			const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
			if (Json->TryGetArrayField(TEXT("servers"), Array))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Array)
				{
					const TSharedPtr<FJsonObject>* Obj = nullptr;
					if (!Value->TryGetObject(Obj))
					{
						continue;
					}

					FGameServerEntry Entry;
					(*Obj)->TryGetStringField(TEXT("ip"), Entry.IP);
					(*Obj)->TryGetNumberField(TEXT("port"), Entry.Port);
					(*Obj)->TryGetStringField(TEXT("nickname"), Entry.HostNickname);
					Entries.Add(Entry);
				}
			}

			UE_LOG(LogTemp, Log, TEXT("[Registry] 서버 %d개"), Entries.Num());
			Self->OnServerListResult.Broadcast(true, Entries);
		});
}
