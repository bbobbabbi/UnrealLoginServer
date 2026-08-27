// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/** 웹 서버와의 HTTP + JSON 통신. 상태를 갖지 않는다. */
namespace WebApi
{
	/** bOk는 연결 성공과 result=="ok"를 모두 만족할 때만 true. */
	using FOnJsonResponse = TFunction<void(bool bOk, const TSharedPtr<FJsonObject>& Json, const FString& FailReason)>;

	void PostJson(
		const FString& BaseUrl,
		const FString& Endpoint,
		const TSharedRef<FJsonObject>& Body,
		FOnJsonResponse OnComplete);

	void Get(
		const FString& BaseUrl,
		const FString& Endpoint,
		FOnJsonResponse OnComplete);
}
