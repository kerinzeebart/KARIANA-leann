// Copyright LEANN Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Http.h"
#include "Dom/JsonObject.h"

DECLARE_DELEGATE_TwoParams(FOnLeannResponse, bool /* bSuccess */, TSharedPtr<FJsonObject> /* Response */);
DECLARE_DELEGATE_TwoParams(FOnLeannError, int32 /* StatusCode */, const FString& /* ErrorMessage */);

/**
 * Search result from LEANN
 */
USTRUCT(BlueprintType)
struct FLeannSearchResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FString Id;

	UPROPERTY(BlueprintReadOnly)
	FString Text;

	UPROPERTY(BlueprintReadOnly)
	float Score;

	UPROPERTY(BlueprintReadOnly)
	FString FilePath;

	UPROPERTY(BlueprintReadOnly)
	int32 LineStart;

	UPROPERTY(BlueprintReadOnly)
	int32 LineEnd;
};

/**
 * Chat response from LEANN
 */
USTRUCT(BlueprintType)
struct FLeannChatResponse
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FString Response;

	UPROPERTY(BlueprintReadOnly)
	TArray<FString> ContextFiles;
};

/**
 * HTTP client for communicating with LEANN server
 */
class LEANNASSISTANT_API FLeannHttpClient
{
public:
	FLeannHttpClient();
	~FLeannHttpClient();

	/** Sets the base URL for the LEANN server */
	void SetBaseUrl(const FString& Url);

	/** Gets the current base URL */
	FString GetBaseUrl() const { return BaseUrl; }

	/**
	 * Check server health
	 * @param OnComplete Callback with success status
	 */
	void CheckHealth(TFunction<void(bool bHealthy, bool bIndexLoaded)> OnComplete);

	/**
	 * Get index status
	 * @param OnComplete Callback with status info
	 */
	void GetStatus(TFunction<void(bool bSuccess, int32 IndexedFiles, int32 TotalPassages, bool bIsIndexing)> OnComplete);

	/**
	 * Trigger index build
	 * @param Paths Optional specific paths to index
	 * @param OnComplete Callback when indexing starts
	 */
	void BuildIndex(const TArray<FString>& Paths, TFunction<void(bool bSuccess, const FString& Message)> OnComplete);

	/**
	 * Perform semantic search
	 * @param Query Search query
	 * @param TopK Number of results to return
	 * @param OnComplete Callback with search results
	 */
	void Search(
		const FString& Query,
		int32 TopK,
		TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete
	);

	/**
	 * Perform semantic search with file filter
	 * @param Query Search query
	 * @param TopK Number of results to return
	 * @param FileFilter Glob pattern for file filtering
	 * @param OnComplete Callback with search results
	 */
	void SearchWithFilter(
		const FString& Query,
		int32 TopK,
		const FString& FileFilter,
		TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete
	);

	/**
	 * Send chat message
	 * @param Message User message
	 * @param TopK Number of context passages to include
	 * @param OnComplete Callback with chat response
	 */
	void Chat(
		const FString& Message,
		int32 TopK,
		TFunction<void(bool bSuccess, const FLeannChatResponse& Response)> OnComplete
	);

	/**
	 * Get context for a file/symbol
	 * @param FilePath Path to the file
	 * @param SymbolName Optional symbol name
	 * @param OnComplete Callback with context results
	 */
	void GetContext(
		const FString& FilePath,
		const FString& SymbolName,
		TFunction<void(bool bSuccess, const TArray<FLeannSearchResult>& Results)> OnComplete
	);

	/**
	 * Get list of indexed files
	 * @param OnComplete Callback with file list
	 */
	void GetIndexedFiles(TFunction<void(bool bSuccess, const TArray<FString>& Files)> OnComplete);

private:
	/** Sends a GET request */
	void SendGetRequest(
		const FString& Endpoint,
		TFunction<void(FHttpResponsePtr Response, bool bSuccess)> OnComplete
	);

	/** Sends a POST request with JSON body */
	void SendPostRequest(
		const FString& Endpoint,
		TSharedPtr<FJsonObject> Body,
		TFunction<void(FHttpResponsePtr Response, bool bSuccess)> OnComplete
	);

	/** Parses a JSON response */
	TSharedPtr<FJsonObject> ParseJsonResponse(FHttpResponsePtr Response);

	/** Parses search results from JSON */
	TArray<FLeannSearchResult> ParseSearchResults(TSharedPtr<FJsonObject> JsonObject);

private:
	FString BaseUrl;
	FHttpModule* HttpModule;
};
