// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TitlePC.generated.h"


class ULoginWidget;
class UTitleWidgetBase;

/**
 *
 */
UCLASS()
class L20260713_DAY03_API ATitlePC : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TObjectPtr<UTitleWidgetBase> TitleWidgetInstance;

	UPROPERTY()
	TObjectPtr<ULoginWidget> LoginWidgetInstance;

private:
	UFUNCTION()
	void HandleLoginResult(bool bSuccess, const FString& Message);

	void ShowTitleWidget();
};
