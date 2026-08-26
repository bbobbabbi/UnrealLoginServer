// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LoginWidget.generated.h"

class UButton;
class UDataGameInstanceSubsystem;
class UEditableTextBox;
class UTextBlock;
class UVerticalBox;

/**
 * 블루프린트 애셋 없이 C++로 위젯 트리를 구성하는 로그인 · 회원가입 화면.
 */
UCLASS()
class L20260713_DAY03_API ULoginWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	virtual void NativeConstruct() override;

	virtual void NativeDestruct() override;

private:
	UPROPERTY()
	TObjectPtr<UEditableTextBox> IDInput;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> PWInput;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> NicknameInput;

	UPROPERTY()
	TObjectPtr<UButton> LoginButton;

	UPROPERTY()
	TObjectPtr<UButton> SignupButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> ResultText;

	UFUNCTION()
	void OnLoginClicked();

	UFUNCTION()
	void OnSignupClicked();

	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	UFUNCTION()
	void HandleSignupResult(bool bSuccess, const FString& Message);

	UDataGameInstanceSubsystem* GetAuth() const;

	UButton* MakeLabeledButton(const FName& Name, const FString& Label);

	void AddRow(UVerticalBox* Box, UWidget* Child, float BottomPadding);

	void SetBusy(bool bBusy);

	void ShowMessage(const FString& Message);
};
