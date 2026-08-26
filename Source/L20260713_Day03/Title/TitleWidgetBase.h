// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TitleWidgetBase.generated.h"

class UButton;
class UEditableTextBox;
class UTextBlock;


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
	void HandleLoginResult(bool bSuccess, const FString& Message);

	void SetButtonsEnabled(bool bEnabled);

	UPROPERTY()
	TObjectPtr<UButton> SignupButton;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;

	/** Connect가 부른 로그인인지 구분한다. 다른 경로의 결과에 반응해 접속하면 안 된다. */
	bool bConnectPending = false;



};
