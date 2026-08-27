// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ServerRegistrySubsystem.h"
#include "ServerListWidget.generated.h"

class UButton;
class UScrollBox;
class UServerListWidget;
class UTextBlock;
class UVerticalBox;

/**
 * 목록의 한 줄. UButton::OnClicked는 인자를 전달하지 못하므로
 * 줄마다 위젯을 하나 두어 자기 항목을 기억하게 한다.
 */
UCLASS()
class L20260713_DAY03_API UServerRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	/** 위젯을 부모에 붙이기 전에 호출한다. */
	void Setup(const FGameServerEntry& InEntry, UServerListWidget* InOwner);

private:
	UFUNCTION()
	void HandleClicked();

	FString FormatLabel() const;

	UPROPERTY()
	TObjectPtr<UButton> RowButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> RowLabel;

	TWeakObjectPtr<UServerListWidget> Owner;
	FGameServerEntry Entry;
};

/**
 * 블루프린트 애셋 없이 C++로 위젯 트리를 구성하는 서버 목록 화면.
 * 고른 주소는 Title의 입력칸으로 넘기고, 접속은 Title의 Connect가 담당한다.
 */
UCLASS()
class L20260713_DAY03_API UServerListWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

	/** 한 줄이 눌렸을 때 UServerRowWidget이 부른다. */
	void SelectServer(const FGameServerEntry& Entry);

private:
	UFUNCTION()
	void HandleRefreshClicked();

	UFUNCTION()
	void HandleCloseClicked();

	UFUNCTION()
	void HandleServerList(bool bSuccess, const TArray<FGameServerEntry>& Servers);

	void RequestList();

	void ShowMessage(const FString& Message);

	UButton* MakeLabeledButton(const FName& Name, const FString& Label);

	UPROPERTY()
	TObjectPtr<UScrollBox> RowBox;

	UPROPERTY()
	TObjectPtr<UButton> RefreshButton;

	UPROPERTY()
	TObjectPtr<UButton> CloseButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;
};
