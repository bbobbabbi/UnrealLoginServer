// Fill out your copyright notice in the Description page of Project Settings.


#include "TitlePC.h"

#include "Blueprint/UserWidget.h"

#include "LoginWidget.h"
#include "TitleWidgetBase.h"
#include "../ServerListWidget.h"


void ATitlePC::BeginPlay()
{
	Super::BeginPlay();

	ShowTitleWidget();

	bShowMouseCursor = true;
	SetInputMode(FInputModeUIOnly());

	UE_LOG(LogTemp, Warning, TEXT("Title %d"), GetNetMode());
}

void ATitlePC::ShowSignupWidget()
{
	if (LoginWidgetInstance)
	{
		return;
	}

	// 회원가입 위젯은 블루프린트 애셋 없이 C++ 클래스로 바로 만든다.
	LoginWidgetInstance = CreateWidget<ULoginWidget>(this, ULoginWidget::StaticClass());
	if (!LoginWidgetInstance)
	{
		return;
	}

	LoginWidgetInstance->AddToViewport();

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ATitlePC::CloseSignupWidget(const FString& StatusMessage)
{
	if (LoginWidgetInstance)
	{
		LoginWidgetInstance->RemoveFromParent();
		LoginWidgetInstance = nullptr;
	}

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Visible);

		if (!StatusMessage.IsEmpty())
		{
			TitleWidgetInstance->ShowStatus(StatusMessage);
		}
	}
}

void ATitlePC::ShowServerListWidget()
{
	if (ServerListWidgetInstance)
	{
		return;
	}

	// 목록 위젯도 블루프린트 애셋 없이 C++ 클래스로 바로 만든다.
	ServerListWidgetInstance = CreateWidget<UServerListWidget>(this, UServerListWidget::StaticClass());
	if (!ServerListWidgetInstance)
	{
		return;
	}

	ServerListWidgetInstance->AddToViewport();

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void ATitlePC::CloseServerListWidget(const FString& SelectedAddress)
{
	if (ServerListWidgetInstance)
	{
		ServerListWidgetInstance->RemoveFromParent();
		ServerListWidgetInstance = nullptr;
	}

	if (TitleWidgetInstance)
	{
		TitleWidgetInstance->SetVisibility(ESlateVisibility::Visible);

		if (!SelectedAddress.IsEmpty())
		{
			TitleWidgetInstance->FillServerIP(SelectedAddress);
		}
	}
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
