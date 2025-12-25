// Copyright LEANN Project. All Rights Reserved.

#include "LeannHttpClient.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"

FLeannHttpClient::FLeannHttpClient()
	: BaseUrl(TEXT("http://127.0.0.1:8765"))
{
	HttpModule = &FHttpModule::Get();
}

FLeannHttpClient::~FLeannHttpClient()
{
}

void FLeannHttpClient::SetBaseUrl(const FString& Url)
{
	BaseUrl = Url;
	// Remove trailing slash if present
	if (BaseUrl.EndsWith(TEXT("/")))
	{
		BaseUrl = BaseUrl.LeftChop(1);
	}
}

void FLeannHttpClient::SendGetRequest(
	const FString& Endpoint,
	TFunction<void(FHttpResponsePtr Response, bool bSuccess)> OnComplete)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = HttpModule->CreateRequest();
	Request->SetURL(BaseUrl + Endpoint);
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			if (OnComplete)
			{
				OnComplete(Response, bConnectedSuccessfully && Response.IsValid() && EHttpResponseCodes::IsOk(Response->GetResponseCode()));
			}
		});

	Request->ProcessRequest();
}

void FLeannHttpClient::SendPostRequest(
	const FString& Endpoint,
	TSharedPtr<FJsonObject> Body,
	TFunction<void(FHttpResponsePtr Response, bool bSuccess)> OnComplete)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = HttpModule->CreateRequest();
	Request->SetURL(BaseUrl + Endpoint);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));

	if (Body.IsValid())
	{
		FString BodyString;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&BodyString);
		FJsonSerializer::Serialize(Body.ToSharedRef(), Writer);
		Request->SetContentAsString(BodyString);
	}

	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete](FHttpRequestPtr Request, FHttpResponsePtr Response, bool bConnectedSuccessfully)
		{
			if (OnComplete)
			{
				OnComplete(Response, bConnectedSuccessfully && Response.IsValid() && EHttpResponseCodes::IsOk(Response->GetResponseCode()));
			}
		});

	Request->ProcessRequest();
}

TSharedPtr<FJsonObject> FLeannHttpClient::ParseJsonResponse(FHttpResponsePtr Response)
{
	if (!Response.IsValid())
	{
		return nullptr;
	}

	FString ResponseContent = Response->GetContentAsString();
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(ResponseContent);

	if (FJsonSerializer::Deserialize(Reader, JsonObject))
	{
		return JsonObject;
	}

	return nullptr;
}

TArray<FLeannSearchResult> FLeannHttpClient::ParseSearchResults(TSharedPtr<FJsonObject> JsonObject)
{
	TArray<FLeannSearchResult> Results;

	if (!JsonObject.IsValid())
	{
		return Results;
	}

	const TArray<TSharedPtr<FJsonValue>>* ResultsArray;
	if (JsonObject->TryGetArrayField(TEXT("results"), ResultsArray))
	{
		for (const TSharedPtr<FJsonValue>& ResultValue : *ResultsArray)
		{
			TSharedPtr<FJsonObject> ResultObj = ResultValue->AsObject();
			if (ResultObj.IsValid())
			{
				FLeannSearchResult Result;
				Result.Id = ResultObj->GetStringField(TEXT("id"));
				Result.Text = ResultObj->GetStringField(TEXT("text"));
				Result.Score = ResultObj->GetNumberField(TEXT("score"));
				Result.FilePath = ResultObj->GetStringField(TEXT("file_path"));

				int32 LineStart = 0;
				int32 LineEnd = 0;
				if (ResultObj->TryGetNumberField(TEXT("line_start"), LineStart))
				{
					Result.LineStart = LineStart;
				}
				if (ResultObj->TryGetNumberField(TEXT("line_end"), LineEnd))
				{
					Result.LineEnd = LineEnd;
				}

				Results.Add(Result);
			}
		}
	}

	return Results;
}

void FLeannHttpClient::CheckHealth(TFunction<void(bool bHealthy, bool bIndexLoaded)> OnComplete)
{
	SendGetRequest(TEXT("/health"), [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		bool bHealthy = false;
		bool bIndexLoaded = false;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				FString Status;
				if (JsonObj->TryGetStringField(TEXT("status"), Status))
				{
					bHealthy = Status == TEXT("healthy");
				}
				JsonObj->TryGetBoolField(TEXT("index_loaded"), bIndexLoaded);
			}
		}

		if (OnComplete)
		{
			OnComplete(bHealthy, bIndexLoaded);
		}
	});
}

void FLeannHttpClient::GetStatus(TFunction<void(bool bSuccess, int32 IndexedFiles, int32 TotalPassages, bool bIsIndexing)> OnComplete)
{
	SendGetRequest(TEXT("/status"), [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		int32 IndexedFiles = 0;
		int32 TotalPassages = 0;
		bool bIsIndexing = false;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				JsonObj->TryGetNumberField(TEXT("indexed_files"), IndexedFiles);
				JsonObj->TryGetNumberField(TEXT("total_passages"), TotalPassages);
				JsonObj->TryGetBoolField(TEXT("is_indexing"), bIsIndexing);
			}
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, IndexedFiles, TotalPassages, bIsIndexing);
		}
	});
}

void FLeannHttpClient::BuildIndex(const TArray<FString>& Paths, TFunction<void(bool bSuccess, const FString& Message)> OnComplete)
{
	TSharedPtr<FJsonObject> Body = MakeShareable(new FJsonObject());

	if (Paths.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> PathsArray;
		for (const FString& Path : Paths)
		{
			PathsArray.Add(MakeShareable(new FJsonValueString(Path)));
		}
		Body->SetArrayField(TEXT("paths"), PathsArray);
	}

	Body->SetBoolField(TEXT("incremental"), true);

	SendPostRequest(TEXT("/index"), Body, [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		FString Message;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				JsonObj->TryGetStringField(TEXT("message"), Message);
			}
		}
		else if (Response.IsValid())
		{
			Message = FString::Printf(TEXT("Failed with code %d"), Response->GetResponseCode());
		}
		else
		{
			Message = TEXT("Connection failed");
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, Message);
		}
	});
}

void FLeannHttpClient::Search(
	const FString& Query,
	int32 TopK,
	TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete)
{
	SearchWithFilter(Query, TopK, TEXT(""), OnComplete);
}

void FLeannHttpClient::SearchWithFilter(
	const FString& Query,
	int32 TopK,
	const FString& FileFilter,
	TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete)
{
	TSharedPtr<FJsonObject> Body = MakeShareable(new FJsonObject());
	Body->SetStringField(TEXT("query"), Query);
	Body->SetNumberField(TEXT("top_k"), TopK);
	Body->SetNumberField(TEXT("complexity"), 64);

	if (!FileFilter.IsEmpty())
	{
		Body->SetStringField(TEXT("file_filter"), FileFilter);
	}

	SendPostRequest(TEXT("/search"), Body, [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		TArray<FLeannSearchResult> Results;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				Results = ParseSearchResults(JsonObj);
			}
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, Results);
		}
	});
}

void FLeannHttpClient::Chat(
	const FString& Message,
	int32 TopK,
	TFunction<void(bool bSuccess, const FLeannChatResponse& Response)> OnComplete)
{
	TSharedPtr<FJsonObject> Body = MakeShareable(new FJsonObject());
	Body->SetStringField(TEXT("message"), Message);
	Body->SetNumberField(TEXT("top_k"), TopK);
	Body->SetBoolField(TEXT("include_context"), true);

	SendPostRequest(TEXT("/chat"), Body, [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		FLeannChatResponse ChatResponse;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				JsonObj->TryGetStringField(TEXT("response"), ChatResponse.Response);

				const TArray<TSharedPtr<FJsonValue>>* FilesArray;
				if (JsonObj->TryGetArrayField(TEXT("context_files"), FilesArray))
				{
					for (const TSharedPtr<FJsonValue>& FileValue : *FilesArray)
					{
						ChatResponse.ContextFiles.Add(FileValue->AsString());
					}
				}
			}
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, ChatResponse);
		}
	});
}

void FLeannHttpClient::GetContext(
	const FString& FilePath,
	const FString& SymbolName,
	TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete)
{
	TSharedPtr<FJsonObject> Body = MakeShareable(new FJsonObject());

	if (!FilePath.IsEmpty())
	{
		Body->SetStringField(TEXT("file_path"), FilePath);
	}
	if (!SymbolName.IsEmpty())
	{
		Body->SetStringField(TEXT("symbol_name"), SymbolName);
	}

	SendPostRequest(TEXT("/context"), Body, [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		TArray<FLeannSearchResult> Results;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				Results = ParseSearchResults(JsonObj);
			}
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, Results);
		}
	});
}

void FLeannHttpClient::GetIndexedFiles(TFunction<void(bool bSuccess, const TArray<FString>& Files)> OnComplete)
{
	SendGetRequest(TEXT("/files"), [this, OnComplete](FHttpResponsePtr Response, bool bSuccess)
	{
		TArray<FString> Files;

		if (bSuccess)
		{
			TSharedPtr<FJsonObject> JsonObj = ParseJsonResponse(Response);
			if (JsonObj.IsValid())
			{
				const TArray<TSharedPtr<FJsonValue>>* FilesArray;
				if (JsonObj->TryGetArrayField(TEXT("files"), FilesArray))
				{
					for (const TSharedPtr<FJsonValue>& FileValue : *FilesArray)
					{
						Files.Add(FileValue->AsString());
					}
				}
			}
		}

		if (OnComplete)
		{
			OnComplete(bSuccess, Files);
		}
	});
}
