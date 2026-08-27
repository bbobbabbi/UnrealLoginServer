// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Engine/EngineBaseTypes.h"
#include "TitleWidgetBase.generated.h"

class UButton;
class UEditableTextBox;
class UTextBlock;

/** 로그인 결과를 누가 기다리는지 구분한다. */
enum class EPendingAction : uint8
{
	None,
	Connect,
	StartServer,
};

/**
 *
 */
UCLASS()
class L20260713_DAY03_API UTitleWidgetBase : public UUserWidget
{
	GENERATED_BODY()

public:

	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

	/** 회원가입 화면이 닫힐 때 결과 문구를 여기에 띄운다. */
	void ShowStatus(const FString& Message);

	/** 서버 목록에서 고른 주소를 입력칸에 넣는다. TitlePC가 호출한다. */
	void FillServerIP(const FString& InAddress);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget")
	TObjectPtr<UButton> StartServerButton;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget", meta = (WidgetBind))
	TObjectPtr<UButton> ConnectServerButton;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget", meta = (WidgetBind))
	TObjectPtr<UEditableTextBox> UserID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget", meta = (WidgetBind))
	TObjectPtr<UEditableTextBox> Password;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Widget", meta = (WidgetBind))
	TObjectPtr<UEditableTextBox> ServerIP;

	UFUNCTION()
	void StartServer();

	UFUNCTION()
	void ConnectServer();

	void SaveData();

private:
	/** 블루프린트 애셋을 고치지 않고 C++로 만들어 붙이는 위젯들. */
	void BuildExtraUI();

	UFUNCTION()
	void OpenSignup();

	UFUNCTION()
	void OpenServerList();

	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleRegisterResult(bool bSuccess, const FString& Message);

	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver,
		ENetworkFailure::Type FailureType, const FString& ErrorString);

	void SetButtonsEnabled(bool bEnabled);

	class UDataGameInstanceSubsystem* GetAuth() const;
	class UServerRegistrySubsystem* GetRegistry() const;

	/** "192.168.0.15:7777"을 호스트와 포트로 나눈다. 포트가 없으면 7777. */
	static void SplitAddress(const FString& InAddress, FString& OutHost, int32& OutPort);

	UPROPERTY()
	TObjectPtr<UButton> SignupButton;

	UPROPERTY()
	TObjectPtr<UButton> ServerListButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	/** 로그인 결과를 기다리는 주체. 다른 경로의 결과에 반응하면 안 된다. */
	EPendingAction PendingAction = EPendingAction::None;

	FDelegateHandle NetworkFailureHandle;
};
