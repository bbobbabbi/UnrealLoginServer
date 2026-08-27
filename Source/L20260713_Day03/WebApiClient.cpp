// Fill out your copyright notice in the Description page of Project Settings.


#include "WebApiClient.h"

#include "HttpModule.h"
#include "Dom/JsonObject.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FHttpRequestRef MakeRequest(const FString& Url, const FString& Verb)
	{
		const FHttpRequestRef Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(Url);
		Request->SetVerb(Verb);
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
		Request->SetTimeout(10.f);
		return Request;
	}

	void HandleResponse(
		FHttpResponsePtr Response,
		bool bConnectedSuccessfully,
		const WebApi::FOnJsonResponse& OnComplete)
	{
		if (!bConnectedSuccessfully || !Response.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("[WebApi] 연결 실패"));
			OnComplete(false, nullptr, TEXT("connection_failed"));
			return;
		}

		const FString Content = Response->GetContentAsString();
		UE_LOG(LogTemp, Log, TEXT("[WebApi] %d %s"), Response->GetResponseCode(), *Content);

		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Content);
		if (!FJsonSerializer::Deserialize(Reader, Json) || !Json.IsValid())
		{
			OnComplete(false, nullptr, TEXT("server_error"));
			return;
		}

		FString Result;
		Json->TryGetStringField(TEXT("result"), Result);
		if (Result == TEXT("ok"))
		{
			OnComplete(true, Json, FString());
			return;
		}

		FString Reason;
		Json->TryGetStringField(TEXT("reason"), Reason);
		OnComplete(false, Json, Reason.IsEmpty() ? TEXT("server_error") : Reason);
	}
}

void WebApi::PostJson(
	const FString& BaseUrl,
	const FString& Endpoint,
	const TSharedRef<FJsonObject>& Body,
	FOnJsonResponse OnComplete)
{
	FString Payload;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Payload);
	FJsonSerializer::Serialize(Body, Writer);

	const FString Url = BaseUrl + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[WebApi] POST %s"), *Url);

	const FHttpRequestRef Request = MakeRequest(Url, TEXT("POST"));
	Request->SetContentAsString(Payload);

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			HandleResponse(Response, bConnectedSuccessfully, OnComplete);
		});

	Request->ProcessRequest();
}

void WebApi::Get(
	const FString& BaseUrl,
	const FString& Endpoint,
	FOnJsonResponse OnComplete)
{
	const FString Url = BaseUrl + Endpoint;
	UE_LOG(LogTemp, Log, TEXT("[WebApi] GET %s"), *Url);

	const FHttpRequestRef Request = MakeRequest(Url, TEXT("GET"));

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			HandleResponse(Response, bConnectedSuccessfully, OnComplete);
		});

	Request->ProcessRequest();
}
