// Fill out your copyright notice in the Description page of Project Settings.


#include "ServerListWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"

#include "Title/TitlePC.h"

// ---------------------------------------------------------------- 한 줄

void UServerRowWidget::Setup(const FGameServerEntry& InEntry, UServerListWidget* InOwner)
{
	Entry = InEntry;
	Owner = InOwner;

	if (RowLabel)
	{
		RowLabel->SetText(FText::FromString(FormatLabel()));
	}
}

FString UServerRowWidget::FormatLabel() const
{
	return FString::Printf(TEXT("%s의 방    %s:%d"),
		*Entry.HostNickname, *Entry.IP, Entry.Port);
}

TSharedRef<SWidget> UServerRowWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		RowButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RowButton"));
		WidgetTree->RootWidget = RowButton;

		RowLabel = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("RowLabel"));
		RowLabel->SetText(FText::FromString(FormatLabel()));
		RowLabel->SetJustification(ETextJustify::Center);

		RowButton->AddChild(RowLabel);
	}

	return Super::RebuildWidget();
}

void UServerRowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (RowButton)
	{
		RowButton->OnClicked.AddDynamic(this, &UServerRowWidget::HandleClicked);
	}
}

void UServerRowWidget::HandleClicked()
{
	if (UServerListWidget* List = Owner.Get())
	{
		List->SelectServer(Entry);
	}
}

// ---------------------------------------------------------------- 목록

TSharedRef<SWidget> UServerListWidget::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(
			UCanvasPanel::StaticClass(), TEXT("Root"));
		WidgetTree->RootWidget = Root;

		UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(
			UVerticalBox::StaticClass(), TEXT("Box"));

		if (UCanvasPanelSlot* BoxSlot = Cast<UCanvasPanelSlot>(Root->AddChild(Box)))
		{
			BoxSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			BoxSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			BoxSlot->SetSize(FVector2D(520.f, 420.f));
		}

		UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("HeaderText"));
		Header->SetText(FText::FromString(TEXT("서버 목록")));
		Header->SetJustification(ETextJustify::Center);

		if (UVerticalBoxSlot* HeaderSlot = Cast<UVerticalBoxSlot>(Box->AddChild(Header)))
		{
			HeaderSlot->SetHorizontalAlignment(HAlign_Fill);
			HeaderSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
		}

		RowBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RowBox"));

		if (UVerticalBoxSlot* RowBoxSlot = Cast<UVerticalBoxSlot>(Box->AddChild(RowBox)))
		{
			RowBoxSlot->SetHorizontalAlignment(HAlign_Fill);
			RowBoxSlot->SetSize(ESlateSizeRule::Fill);
			RowBoxSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
		}

		UHorizontalBox* Buttons = WidgetTree->ConstructWidget<UHorizontalBox>(
			UHorizontalBox::StaticClass(), TEXT("Buttons"));

		if (UVerticalBoxSlot* ButtonsSlot = Cast<UVerticalBoxSlot>(Box->AddChild(Buttons)))
		{
			ButtonsSlot->SetHorizontalAlignment(HAlign_Fill);
			ButtonsSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		}

		RefreshButton = MakeLabeledButton(TEXT("RefreshButton"), TEXT("새로고침"));
		if (UHorizontalBoxSlot* RefreshSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChild(RefreshButton)))
		{
			RefreshSlot->SetSize(ESlateSizeRule::Fill);
			RefreshSlot->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
		}

		CloseButton = MakeLabeledButton(TEXT("CloseButton"), TEXT("닫기"));
		if (UHorizontalBoxSlot* CloseSlot = Cast<UHorizontalBoxSlot>(Buttons->AddChild(CloseButton)))
		{
			CloseSlot->SetSize(ESlateSizeRule::Fill);
		}

		StatusText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("StatusText"));
		StatusText->SetText(FText::GetEmpty());
		StatusText->SetJustification(ETextJustify::Center);

		if (UVerticalBoxSlot* StatusSlot = Cast<UVerticalBoxSlot>(Box->AddChild(StatusText)))
		{
			StatusSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}

	return Super::RebuildWidget();
}

UButton* UServerListWidget::MakeLabeledButton(const FName& Name, const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(FText::FromString(Label));
	Text->SetJustification(ETextJustify::Center);

	Button->AddChild(Text);
	return Button;
}

void UServerListWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (RefreshButton)
	{
		RefreshButton->OnClicked.AddDynamic(this, &UServerListWidget::HandleRefreshClicked);
	}

	if (CloseButton)
	{
		CloseButton->OnClicked.AddDynamic(this, &UServerListWidget::HandleCloseClicked);
	}

	if (UGameInstance* GI = GetGameInstance())
	{
		if (UServerRegistrySubsystem* Registry = GI->GetSubsystem<UServerRegistrySubsystem>())
		{
			Registry->OnServerListResult.AddDynamic(this, &UServerListWidget::HandleServerList);
		}
	}

	RequestList();
}

void UServerListWidget::NativeDestruct()
{
	// 위젯이 사라진 뒤 브로드캐스트가 와도 안전해야 한다.
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UServerRegistrySubsystem* Registry = GI->GetSubsystem<UServerRegistrySubsystem>())
		{
			Registry->OnServerListResult.RemoveDynamic(this, &UServerListWidget::HandleServerList);
		}
	}

	Super::NativeDestruct();
}

void UServerListWidget::RequestList()
{
	UGameInstance* GI = GetGameInstance();
	UServerRegistrySubsystem* Registry = GI ? GI->GetSubsystem<UServerRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	if (RefreshButton)
	{
		RefreshButton->SetIsEnabled(false);
	}

	ShowMessage(TEXT("불러오는 중..."));
	Registry->RequestServerList();
}

void UServerListWidget::HandleRefreshClicked()
{
	RequestList();
}

void UServerListWidget::HandleCloseClicked()
{
	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->CloseServerListWidget();
	}
}

void UServerListWidget::HandleServerList(bool bSuccess, const TArray<FGameServerEntry>& Servers)
{
	if (RefreshButton)
	{
		RefreshButton->SetIsEnabled(true);
	}

	if (!RowBox)
	{
		return;
	}

	RowBox->ClearChildren();

	if (!bSuccess)
	{
		ShowMessage(TEXT("목록을 받지 못했습니다."));
		return;
	}

	if (Servers.Num() == 0)
	{
		ShowMessage(TEXT("열려 있는 서버가 없습니다."));
		return;
	}

	for (const FGameServerEntry& Entry : Servers)
	{
		UServerRowWidget* Row = CreateWidget<UServerRowWidget>(
			GetOwningPlayer(), UServerRowWidget::StaticClass());
		if (!Row)
		{
			continue;
		}

		// 부모에 붙기 전에 항목을 넣어야 RebuildWidget이 문구를 만들 수 있다.
		Row->Setup(Entry, this);
		RowBox->AddChild(Row);
	}

	ShowMessage(FString::Printf(TEXT("서버 %d개"), Servers.Num()));
}

void UServerListWidget::SelectServer(const FGameServerEntry& Entry)
{
	// 포트가 기본값이면 IP만 넣는다. 사용자가 직접 치던 형식과 같게 유지한다.
	const FString Address = (Entry.Port == UServerRegistrySubsystem::DefaultGamePort)
		? Entry.IP
		: FString::Printf(TEXT("%s:%d"), *Entry.IP, Entry.Port);

	if (ATitlePC* PC = GetOwningPlayer<ATitlePC>())
	{
		PC->CloseServerListWidget(Address);
	}
}

void UServerListWidget::ShowMessage(const FString& Message)
{
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(Message));
	}
}
