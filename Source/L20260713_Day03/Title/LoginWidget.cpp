// Fill out your copyright notice in the Description page of Project Settings.


#include "LoginWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"

#include "../DataGameInstanceSubsystem.h"

TSharedRef<SWidget> ULoginWidget::RebuildWidget()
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
			BoxSlot->SetSize(FVector2D(360.f, 320.f));
		}

		UTextBlock* Header = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("HeaderText"));
		Header->SetText(FText::FromString(TEXT("LOGIN")));
		Header->SetJustification(ETextJustify::Center);
		AddRow(Box, Header, 16.f);

		IDInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("IDInput"));
		IDInput->SetHintText(FText::FromString(TEXT("ID")));
		AddRow(Box, IDInput, 8.f);

		PWInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("PWInput"));
		PWInput->SetHintText(FText::FromString(TEXT("Password")));
		PWInput->SetIsPassword(true);
		AddRow(Box, PWInput, 8.f);

		NicknameInput = WidgetTree->ConstructWidget<UEditableTextBox>(
			UEditableTextBox::StaticClass(), TEXT("NicknameInput"));
		NicknameInput->SetHintText(FText::FromString(TEXT("Nickname (회원가입 시에만)")));
		AddRow(Box, NicknameInput, 16.f);

		LoginButton = MakeLabeledButton(TEXT("LoginButton"), TEXT("로그인"));
		AddRow(Box, LoginButton, 8.f);

		SignupButton = MakeLabeledButton(TEXT("SignupButton"), TEXT("회원가입"));
		AddRow(Box, SignupButton, 16.f);

		ResultText = WidgetTree->ConstructWidget<UTextBlock>(
			UTextBlock::StaticClass(), TEXT("ResultText"));
		ResultText->SetText(FText::GetEmpty());
		ResultText->SetJustification(ETextJustify::Center);
		AddRow(Box, ResultText, 0.f);
	}

	return Super::RebuildWidget();
}

UButton* ULoginWidget::MakeLabeledButton(const FName& Name, const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);

	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(
		UTextBlock::StaticClass(), FName(*(Name.ToString() + TEXT("_Label"))));
	Text->SetText(FText::FromString(Label));
	Text->SetJustification(ETextJustify::Center);

	Button->AddChild(Text);
	return Button;
}

void ULoginWidget::AddRow(UVerticalBox* Box, UWidget* Child, float BottomPadding)
{
	if (UVerticalBoxSlot* RowSlot = Cast<UVerticalBoxSlot>(Box->AddChild(Child)))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Fill);
		RowSlot->SetPadding(FMargin(0.f, 0.f, 0.f, BottomPadding));
	}
}

void ULoginWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (LoginButton)
	{
		LoginButton->OnClicked.AddDynamic(this, &ULoginWidget::OnLoginClicked);
	}

	if (SignupButton)
	{
		SignupButton->OnClicked.AddDynamic(this, &ULoginWidget::OnSignupClicked);
	}

	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.AddDynamic(this, &ULoginWidget::HandleLoginResult);
		Auth->OnSignupResult.AddDynamic(this, &ULoginWidget::HandleSignupResult);
	}
}

void ULoginWidget::NativeDestruct()
{
	// 위젯이 사라진 뒤 브로드캐스트가 와도 안전해야 한다.
	if (UDataGameInstanceSubsystem* Auth = GetAuth())
	{
		Auth->OnLoginResult.RemoveDynamic(this, &ULoginWidget::HandleLoginResult);
		Auth->OnSignupResult.RemoveDynamic(this, &ULoginWidget::HandleSignupResult);
	}

	Super::NativeDestruct();
}

UDataGameInstanceSubsystem* ULoginWidget::GetAuth() const
{
	UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UDataGameInstanceSubsystem>() : nullptr;
}

void ULoginWidget::OnLoginClicked()
{
	const FString ID = IDInput ? IDInput->GetText().ToString() : FString();
	const FString PW = PWInput ? PWInput->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowMessage(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	SetBusy(true);
	Auth->RequestLogin(ID, PW);
}

void ULoginWidget::OnSignupClicked()
{
	const FString ID = IDInput ? IDInput->GetText().ToString() : FString();
	const FString PW = PWInput ? PWInput->GetText().ToString() : FString();
	const FString Nick = NicknameInput ? NicknameInput->GetText().ToString() : FString();

	if (ID.IsEmpty() || PW.IsEmpty())
	{
		ShowMessage(TEXT("ID와 비밀번호를 입력하세요."));
		return;
	}

	if (Nick.IsEmpty())
	{
		ShowMessage(TEXT("닉네임을 입력하세요."));
		return;
	}

	UDataGameInstanceSubsystem* Auth = GetAuth();
	if (!Auth)
	{
		ShowMessage(TEXT("서버 오류가 발생했습니다."));
		return;
	}

	SetBusy(true);
	Auth->RequestSignup(ID, PW, Nick);
}

void ULoginWidget::HandleLoginResult(bool bSuccess, const FString& Message)
{
	SetBusy(false);
	ShowMessage(Message);
}

void ULoginWidget::HandleSignupResult(bool bSuccess, const FString& Message)
{
	SetBusy(false);
	ShowMessage(Message);
}

void ULoginWidget::SetBusy(bool bBusy)
{
	if (LoginButton)
	{
		LoginButton->SetIsEnabled(!bBusy);
	}

	if (SignupButton)
	{
		SignupButton->SetIsEnabled(!bBusy);
	}

	if (bBusy)
	{
		ShowMessage(TEXT("요청 중..."));
	}
}

void ULoginWidget::ShowMessage(const FString& Message)
{
	if (ResultText)
	{
		ResultText->SetText(FText::FromString(Message));
	}
}
