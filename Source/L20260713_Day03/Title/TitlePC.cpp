// Fill out your copyright notice in the Description page of Project Settings.


#include "TitlePC.h"

#include "Engine/GameInstance.h"

#include "LoginWidget.h"
#include "TitleWidgetBase.h"
#include "../DataGameInstanceSubsystem.h"


void ATitlePC::BeginPlay()
{
	Super::BeginPlay();

	// 로그인 위젯은 블루프린트 애셋 없이 C++ 클래스로 바로 만든다.
	LoginWidgetInstance = CreateWidget<ULoginWidget>(this, ULoginWidget::StaticClass());
	if (LoginWidgetInstance)
	{
		LoginWidgetInstance->AddToViewport();
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.AddDynamic(this, &ATitlePC::HandleLoginResult);
		}
	}

	bShowMouseCursor = true;
	SetInputMode(FInputModeUIOnly());

	UE_LOG(LogTemp, Warning, TEXT("Title %d"), GetNetMode());
}

void ATitlePC::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 서브시스템은 GameInstance 수명이라 이 컨트롤러보다 오래 산다.
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.RemoveDynamic(this, &ATitlePC::HandleLoginResult);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ATitlePC::HandleLoginResult(bool bSuccess, const FString& Message)
{
	if (!bSuccess)
	{
		return;
	}

	// RemoveFromParent가 위젯의 NativeDestruct를 부르고, 거기서 지금 브로드캐스트 중인
	// OnLoginResult에 RemoveDynamic을 호출한다. 언리얼의 멀티캐스트 델리게이트는 호출
	// 목록의 사본을 순회하므로 브로드캐스트 도중 제거해도 안전하다.
	if (LoginWidgetInstance)
	{
		LoginWidgetInstance->RemoveFromParent();
		LoginWidgetInstance = nullptr;
	}

	ShowTitleWidget();
}

void ATitlePC::ShowTitleWidget()
{
	//path
	FSoftClassPath TitleWidgetClass(TEXT("/Script/UMGEditor.WidgetBlueprint'/Game/Blueprints/Title/UI/WBP_Title.WBP_Title_C'"));

	//#include
	UClass* WidgetClass = TitleWidgetClass.TryLoadClass<UTitleWidgetBase>();
	if (WidgetClass)
	{
		//new
		TitleWidgetInstance = CreateWidget<UTitleWidgetBase>(this, WidgetClass);
		if (TitleWidgetInstance)
		{
			TitleWidgetInstance->AddToViewport();
		}
	}
}
