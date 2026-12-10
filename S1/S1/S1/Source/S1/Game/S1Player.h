// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Game/S1Creature.h"
#include "InputActionValue.h"
#include "Protocol.pb.h"
#include "S1Player.generated.h"

UCLASS()

class S1_API AS1Player : public AS1Creature
{
	GENERATED_BODY()

public:
	AS1Player(const FObjectInitializer& InInitializer = FObjectInitializer::Get());
	UFUNCTION(BlueprintCallable)
	void SetAppearance(const FString& InNickname, float InHead, float InLeg, float InTorso);
	void ShowChatBubble(const FString& InMessage);
	void ClearChatBubble();
	UPROPERTY(Transient) TObjectPtr<class UWidgetComponent> ChatBubbleDisplay;
	double ChatBubbleUntil = 0;
	UPROPERTY(BlueprintReadOnly) FString Nickname;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UWidgetComponent> NicknameDisplay;
	virtual ~AS1Player();

protected:
	virtual void BeginPlay();
	virtual void Tick(float DeltaSeconds) override;

public:
	bool IsMyPlayer();

	bool IsNetworkAirborne() const
	{
		return DestInfo->state() == Protocol::MOVE_STATE_JUMP;
	}

	Protocol::MoveState GetMoveState()
	{
		return PlayerInfo->state();
	}

	void SetMoveState(Protocol::MoveState State);

public:
	void SetPlayerInfo(const Protocol::PosInfo& Info);
	void SetDestInfo(const Protocol::PosInfo& Info);

	Protocol::PosInfo* GetPlayerInfo()
	{
		return PlayerInfo;
	}

protected:
	struct FRemoteSample
	{
		double Time = 0;
		FVector Position;
		float Yaw = 0;
	};

	TArray<FRemoteSample> RemoteSamples;
	class Protocol::PosInfo* PlayerInfo; // 현재 위치
	class Protocol::PosInfo* DestInfo;	 // 목적지
};
