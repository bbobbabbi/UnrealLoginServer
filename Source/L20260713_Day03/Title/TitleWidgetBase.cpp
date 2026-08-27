// Fill out your copyright notice in the Description page of Project Settings.


#include "TitleWidgetBase.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "TitlePC.h"
#include "../DataGameInstanceSubsystem.h"
#include "../ServerRegistrySubsystem.h"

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

	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.AddDynamic(this, &UTitleWidgetBase::HandleLoginResult);
	}

	if (UServerRegistrySubsystem* Registry = GetRegistry())
	{
		Registry->OnRegisterResult.AddDynamic(this, &UTitleWidgetBase::HandleRegisterResult);
	}

	// 죽은 방으로 이동하면 버튼이 잠긴 채 화면이 멈춘다. 실패를 받아 되돌린다.
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(
			this, &UTitleWidgetBase::HandleNetworkFailure);
	}
}

void UTitleWidgetBase::NativeDestruct()
{
	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.RemoveDynamic(this, &UTitleWidgetBase::HandleLoginResult);
	}

	if (UServerRegistrySubsystem* Registry = GetRegistry())
	{
		Registry->OnRegisterResult.RemoveDynamic(this, &UTitleWidgetBase::HandleRegisterResult);
	}

	if (GEngine && NetworkFailureHandle.IsValid())
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		NetworkFailureHandle.Reset();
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

	UTextBlock* ListLabel = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), TEXT("ServerListButtonLabel"));
	ListLabel->SetText(FText::FromString(TEXT("서버 목록")));
	ListLabel->SetJustification(ETextJustify::Center);

	ServerListButton = WidgetTree->ConstructWidget<UButton>(
		UButton::StaticClass(), TEXT("ServerListButton"));
	ServerListButton->AddChild(ListLabel);

	if (UCanvasPanelSlot* ListSlot = Cast<UCanvasPanelSlot>(Root->AddChild(ServerListButton)))
	{
		ListSlot->SetAnchors(FAnchors(1.f, 1.f));
		ListSlot->SetAlignment(FVector2D(1.f, 1.f));
		ListSlot->SetPosition(FVector2D(-210.f, -40.f));
		ListSlot->SetSize(FVector2D(160.f, 48.f));
	}

	ServerListButton->OnClicked.AddDynamic(this, &UTitleWidgetBase::OpenServerList);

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

	if (ServerListButton)
	{
		ServerListButton->SetIsEnabled(bEnabled);
	}
}

void UTitleWidgetBase::StartServer()
{
	SaveData();

	const FString ID = UserID ? UserID->GetText().ToString() : FString();
	const FString PW = Password ? Password->GetText().ToString() : FString();

	// 방장 닉네임을 목록에 실어야 하므로 로그인이 필요해졌다.
	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowStatus(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowStatus(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	// 이동이 시작되면 버튼을 잠근다. Connect가 건 접속과 겹치면 엔진이 크래시한다.
	PendingAction = EPendingAction::StartServer;
	SetButtonsEnabled(false);
	ShowStatus(TEXT("로그인 중..."));
	Auth->RequestLogin(ID, PW);
}

void UTitleWidgetBase::ConnectServer()
{
	SaveData();

	const FString ID = UserID ? UserID->GetText().ToString() : FString();
	const FString PW = Password ? Password->GetText().ToString() : FString();
	const FString Address = ServerIP ? ServerIP->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowStatus(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	// 비어 있으면 OpenLevel이 조용히 실패해 화면에 그대로 머문다.
	if (Address.IsEmpty())
	{
		ShowStatus(TEXT("서버 IP를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowStatus(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	FString Host;
	int32 Port = 0;
	SplitAddress(Address, Host, Port);

	// 로그인과 방 존재 확인을 모두 통과해야 접속한다. 결과는 HandleLoginResult에서 받는다.
	PendingAction = EPendingAction::Connect;
	SetButtonsEnabled(false);
	ShowStatus(TEXT("로그인 중..."));
	Auth->RequestLoginForServer(ID, PW, Host, Port);
}

void UTitleWidgetBase::HandleLoginResult(bool bSuccess, const FString& Message)
{
	// 회원가입 화면 등 다른 경로가 부른 로그인 결과에는 반응하지 않는다.
	const EPendingAction Action = PendingAction;
	if (Action == EPendingAction::None)
	{
		return;
	}
	PendingAction = EPendingAction::None;

	if (!bSuccess)
	{
		// 실패했을 때만 버튼을 돌려준다. 성공하면 곧바로 이동하므로 잠근 채로 둔다.
		SetButtonsEnabled(true);
		ShowStatus(Message);
		return;
	}

	if (Action == EPendingAction::StartServer)
	{
		UServerRegistrySubsystem* Registry = GetRegistry();
		if (!Registry)
		{
			SetButtonsEnabled(true);
			ShowStatus(TEXT("서버 오류가 발생했습니다."));
			return;
		}

		ShowStatus(TEXT("서버 등록 중..."));
		Registry->RegisterServer(
			UserID ? UserID->GetText().ToString() : FString(),
			Password ? Password->GetText().ToString() : FString());
		return;
	}

	// 성공하면 환영 문구에 머무르지 않고 바로 접속한다.
	FString Host;
	int32 Port = 0;
	SplitAddress(ServerIP ? ServerIP->GetText().ToString() : FString(), Host, Port);

	ShowStatus(FString::Printf(TEXT("%s:%d 접속 중..."), *Host, Port));
	UE_LOG(LogTemp, Log, TEXT("[Title] 로그인 성공, %s:%d 로 이동"), *Host, Port);

	UGameplayStatics::OpenLevel(GetWorld(),
		FName(*FString::Printf(TEXT("%s:%d"), *Host, Port)),
		true,
		TEXT("Key=100"));
}

void UTitleWidgetBase::HandleRegisterResult(bool bSuccess, const FString& Message)
{
	// 등록된 주소를 그대로 보여준다. 가상 어댑터가 잡혔다면 여기서 드러난다.
	ShowStatus(Message);

	if (!bSuccess)
	{
		// 아무도 찾을 수 없는 방을 여느니 열지 않는다.
		SetButtonsEnabled(true);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Title] 등록 완료, Lobby 를 Listen 으로 연다"));

	UGameplayStatics::OpenLevel(GetWorld(), TEXT("Lobby"), true, TEXT("Listen"));
}

void UTitleWidgetBase::HandleNetworkFailure(
	UWorld* World, UNetDriver* NetDriver,
	ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	// 엔진 전역 델리게이트라 PIE 다중 인스턴스에서는 남의 실패도 들어온다.
	// 다만 PendingNetDriver 단계의 실패는 World가 null로 오므로 그건 걸러내면 안 된다.
	if (World && World != GetWorld())
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[Title] 접속 실패 %s : %s"),
		ENetworkFailure::ToString(FailureType), *ErrorString);

	SetButtonsEnabled(true);
	ShowStatus(TEXT("서버에 접속하지 못했습니다."));
}

void UTitleWidgetBase::FillServerIP(const FString& InAddress)
{
	if (ServerIP)
	{
		ServerIP->SetText(FText::FromString(InAddress));
	}

	ShowStatus(FString::Printf(TEXT("%s 선택됨. Connect를 누르세요."), *InAddress));
}

void UTitleWidgetBase::OpenServerList()
{
	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->ShowServerListWidget();
	}
}

UDataGameInstanceSubsystem* UTitleWidgetBase::GetAuth() const
{
	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	return GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
}

UServerRegistrySubsystem* UTitleWidgetBase::GetRegistry() const
{
	UGameInstance* GI = UGameplayStatics::GetGameInstance(GetWorld());
	return GI ? GI->GetSubsystem<UServerRegistrySubsystem>() : nullptr;
}

void UTitleWidgetBase::SplitAddress(const FString& InAddress, FString& OutHost, int32& OutPort)
{
	OutHost = InAddress;
	OutPort = UServerRegistrySubsystem::DefaultGamePort;

	FString PortPart;
	if (InAddress.Split(TEXT(":"), &OutHost, &PortPart))
	{
		const int32 Parsed = FCString::Atoi(*PortPart);
		if (Parsed > 0)
		{
			OutPort = Parsed;
		}
	}

	OutHost.TrimStartAndEndInline();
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
