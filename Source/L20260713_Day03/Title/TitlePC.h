// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TitlePC.generated.h"


class ULoginWidget;
class UTitleWidgetBase;
class UServerListWidget;

/**
 *
 */
UCLASS()
class L20260713_DAY03_API ATitlePC : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

	/** Title 화면의 회원가입 버튼이 부른다. Title을 감추고 회원가입 화면을 띄운다. */
	void ShowSignupWidget();

	/** 회원가입 화면을 닫고 Title로 돌아간다. StatusMessage가 있으면 Title에 표시한다. */
	void CloseSignupWidget(const FString& StatusMessage = FString());

	/** Title 화면의 서버 목록 버튼이 부른다. Title을 감추고 목록 화면을 띄운다. */
	void ShowServerListWidget();

	/** 목록 화면을 닫는다. SelectedAddress가 있으면 Title의 입력칸에 넣는다. */
	void CloseServerListWidget(const FString& SelectedAddress = FString());

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TObjectPtr<UTitleWidgetBase> TitleWidgetInstance;

	UPROPERTY()
	TObjectPtr<ULoginWidget> LoginWidgetInstance;

	UPROPERTY()
	TObjectPtr<UServerListWidget> ServerListWidgetInstance;

private:
	void ShowTitleWidget();
};
