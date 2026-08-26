// Fill out your copyright notice in the Description page of Project Settings.


#include "TitleWidgetBase.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "TitlePC.h"
#include "../DataGameInstanceSubsystem.h"

void UTitleWidgetBase::NativeConstruct()
{
	Super::NativeConstruct();


	StartServerButton = Cast<UButton>(GetWidgetFromName(TEXT("StartServerButton")));
	if (StartServerButton)
	{
		StartServerButton->OnClicked.AddDynamic(this, &UTitleWidgetBase::StartServer);
	}

	if (ConnectServerButton)
	{
		ConnectServerButton->OnClicked.AddDynamic(this, &UTitleWidgetBase::ConnectServer);
	}

	BuildExtraUI();

	if (UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld()))
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.AddDynamic(this, &UTitleWidgetBase::HandleLoginResult);
		}
	}
}

void UTitleWidgetBase::NativeDestruct()
{
	if (UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld()))
	{
		if (UDataGameInstanceSubsystem* Auth = GI->GetSubsystem<UDataGameInstanceSubsystem>())
		{
			Auth->OnLoginResult.RemoveDynamic(this, &UTitleWidgetBase::HandleLoginResult);
		}
	}

	Super::NativeDestruct();
}

void UTitleWidgetBase::BuildExtraUI()
{
	// 블루프린트 애셋은 그대로 두고 런타임에 자식을 추가한다.
	UCanvasPanel* Root = Cast<UCanvasPanel>(WidgetTree ? WidgetTree->RootWidget : nullptr);
	if (!Root)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Title] 루트가 CanvasPanel이 아니라 회원가입 버튼을 붙이지 못했다."));
		return;
	}

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("SignupButtonLabel"));
	Label->SetText(FText::FromString(TEXT("회원가입")));
	Label->SetJustification(ETextJustify::Center);

	SignupButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SignupButton"));
	SignupButton->AddChild(Label);

	if (UCanvasPanelSlot* ButtonSlot = Cast<UCanvasPanelSlot>(Root->AddChild(SignupButton)))
	{
		ButtonSlot->SetAnchors(FAnchors(1.f, 1.f));
		ButtonSlot->SetAlignment(FVector2D(1.f, 1.f));
		ButtonSlot->SetPosition(FVector2D(-40.f, -40.f));
		ButtonSlot->SetSize(FVector2D(160.f, 48.f));
	}

	SignupButton->OnClicked.AddDynamic(this, &UTitleWidgetBase::OpenSignup);

	StatusText = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("StatusText"));
	StatusText->SetText(FText::GetEmpty());
	StatusText->SetJustification(ETextJustify::Center);

	if (UCanvasPanelSlot* TextSlot = Cast<UCanvasPanelSlot>(Root->AddChild(StatusText)))
	{
		TextSlot->SetAnchors(FAnchors(0.5f, 1.f));
		TextSlot->SetAlignment(FVector2D(0.5f, 1.f));
		TextSlot->SetPosition(FVector2D(0.f, -110.f));
		TextSlot->SetSize(FVector2D(520.f, 32.f));
	}
}

void UTitleWidgetBase::OpenSignup()
{
	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->ShowSignupWidget();
	}
}

void UTitleWidgetBase::ShowStatus(const FString& Message)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Message));
	}
}

void UTitleWidgetBase::SetButtonsEnabled(bool bEnabled)
{
	if (StartServerButton)
	{
		StartServerButton->SetIsEnabled(bEnabled);
	}

	if (ConnectServerButton)
	{
		ConnectServerButton->SetIsEnabled(bEnabled);
	}

	if (SignupButton)
	{
		SignupButton->SetIsEnabled(bEnabled);
	}
}

void UTitleWidgetBase::HandleLoginResult(bool bSuccess, const FString& Message)
{
	// 회원가입 화면 등 다른 경로가 부른 로그인 결과에는 반응하지 않는다.
	if (!bConnectPending)
	{
		return;
	}
	bConnectPending = false;

	if (!bSuccess)
	{
		// 실패했을 때만 버튼을 돌려준다. 성공하면 곧바로 이동하므로 잠근 채로 둔다.
		SetButtonsEnabled(true);
		ShowStatus(Message);
		return;
	}

	// 성공하면 환영 문구에 머무르지 않고 바로 접속한다.
	const FString IP = ServerIP ? ServerIP->GetText().ToString() : FString();
	ShowStatus(FString::Printf(TEXT("%s 접속 중..."), *IP));

	UE_LOG(LogTemp, Log, TEXT("[Title] 로그인 성공, %s 로 이동"), *IP);

	UGameplayStatics::OpenLevel(GetWorld(),
		FName(IP),
		true,
		TEXT("Key=100")
	);
}

void UTitleWidgetBase::StartServer()
{
	SaveData();

	// 이동이 시작되면 버튼을 잠근다. Connect가 건 접속과 겹치면 엔진이 크래시한다.
	SetButtonsEnabled(false);
	ShowStatus(TEXT("Lobby 여는 중..."));

	UE_LOG(LogTemp, Log, TEXT("[Title] Lobby 를 Listen 으로 연다"));

	UGameplayStatics::OpenLevel(GetWorld(),
		TEXT("Lobby"),
		true,
		TEXT("Listen")
	);
}

void UTitleWidgetBase::ConnectServer()
{
	SaveData();

	const FString ID = UserID ? UserID->GetText().ToString() : FString();
	const FString PW = Password ? Password->GetText().ToString() : FString();
	const FString IP = ServerIP ? ServerIP->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowStatus(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	// 비어 있으면 OpenLevel이 조용히 실패해 화면에 그대로 머문다.
	if (IP.IsEmpty())
	{
		ShowStatus(TEXT("서버 IP를 입력하세요."));
		return;
	}

	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	UDataGameInstanceSubsystem* Auth = GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
	if (!Auth)
	{
		ShowStatus(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	// 로그인에 성공해야 접속한다. 결과는 HandleLoginResult에서 받는다.
	bConnectPending = true;
	SetButtonsEnabled(false);
	ShowStatus(TEXT("로그인 중..."));
	Auth->RequestLogin(ID, PW);
}

void UTitleWidgetBase::SaveData()
{
	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	if (GI)
	{
		UDataGameInstanceSubsystem* MySubSystem = GI->GetSubsystem<UDataGameInstanceSubsystem>();
		if (MySubSystem)
		{
			MySubSystem->UserID = UserID->GetText().ToString();
			MySubSystem->Password = Password->GetText().ToString();
			MySubSystem->ServerIP = ServerIP->GetText().ToString();
		}
	}
}
