// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "S1.h"
#include "S1GameInstance.generated.h"

class AS1Player;
/**
 * 
 */
UCLASS()

class S1_API US1GameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	uint32 ChatRoomId = 0;
	FString ChatRoomName;
	TArray<FString> ChatMessages;
	uint64 ChatRevision = 0;
	void ReceiveChat(const Protocol::S_CHAT& InPacket);
	void ReceiveMapRoom(const Protocol::S_ROOM_STATE& InPacket);
	bool SendChat(const FString& InMessage);
	virtual void Shutdown() override;
	UFUNCTION(BlueprintCallable) bool SubmitLogin(const FString& InUsername, const FString& InPassword);

	UFUNCTION(BlueprintPure) bool IsLoggedIn() const
	{
		return LoggedIn;
	}

	UFUNCTION(BlueprintPure) bool IsAdministrator() const
	{
		return Administrator;
	}

	void ReceiveLogin(bool InSuccess, bool InAdministrator);
	void CompleteLogin();
	FString LoginStatus;
	bool LoginRequested = false;
	bool LoggedIn = false;

	UFUNCTION(BlueprintPure) bool IsAuthenticated() const
	{
		return Authenticated;
	}

	UFUNCTION(BlueprintCallable) void EnterWithProfession(int32 InProfession);
	bool Authenticated = false;
	bool EntryRequested = false;
	int32 SelectedProfession = 0;
	FString SelectedNickname;
	FVector SelectedProportions = FVector(1.f);
	bool Administrator = false;
	FString PendingUsername;
	FString PendingPassword;
	UFUNCTION(BlueprintCallable)
	void ConnectToGameServer();

	UFUNCTION(BlueprintCallable)
	void DisconnectFromGameServer();

	UFUNCTION(BlueprintCallable)
	void HandleRecvPackets();

	void SendPacket(SendBufferRef SendBuffer);

public:
	void HandleSpawn(const Protocol::ObjectInfo& PlayerInfo, bool IsMine);
	void HandleSpawn(const Protocol::S_ENTER_GAME& EnterGamePkt);
	void HandleSpawn(const Protocol::S_SPAWN& SpawnPkt);

	void HandleDespawn(uint64 ObjectId);
	void HandleDespawn(const Protocol::S_DESPAWN& DespawnPkt);

	void HandleMove(const Protocol::S_MOVE& MovePkt);

public:
	// GameServer
	class FSocket* Socket;
	FString IpAddress = TEXT("127.0.0.1");
	int16 Port = 7777;
	TSharedPtr<class PacketSession> GameServerSession;

public:
	UPROPERTY(EditAnywhere)
	TSubclassOf<AS1Player> OtherPlayerClass;

	AS1Player* MyPlayer;
	TMap<uint64, AS1Player*> Players;
};
