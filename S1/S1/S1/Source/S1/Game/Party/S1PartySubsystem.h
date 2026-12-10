#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Protocol.pb.h"
#include "S1PartySubsystem.generated.h"

class AS1PartyCompanion;
class US1PartyMenu;
class AS1Player;
class PacketSession;

USTRUCT(BlueprintType)

struct FS1PartyMember
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) int64 Id = 0;
	UPROPERTY(BlueprintReadOnly) int64 OwnerId = 0;
	UPROPERTY(BlueprintReadOnly) int64 LeaderId = 0;
	UPROPERTY(BlueprintReadOnly) FString Name;
	UPROPERTY(BlueprintReadOnly) bool IsAI = false;
	UPROPERTY(BlueprintReadOnly) int32 Skin = 0;
	UPROPERTY(BlueprintReadOnly) float Health = 1000.f;
	UPROPERTY(BlueprintReadOnly) float MaxHealth = 1000.f;
	UPROPERTY(BlueprintReadOnly) float Mana = 400.f;
	UPROPERTY(BlueprintReadOnly) float MaxMana = 400.f;
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
};

UCLASS()

class S1_API US1PartySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;

	virtual TStatId GetStatId() const override
	{
		RETURN_QUICK_DECLARE_CYCLE_STAT(US1PartySubsystem, STATGROUP_Tickables);
	}

	virtual void Deinitialize() override;
	void ResetForRoom();
	void ApplySnapshot(const Protocol::S_PARTY_SNAPSHOT& InPacket);
	void ApplyCast(const Protocol::S_PARTY_CAST& InPacket);
	static US1PartySubsystem* ForSession(const PacketSession* InSession);
	UFUNCTION(BlueprintCallable, Category = "Party") void SendAction(int32 InAction, int64 InTarget = 0);
	UFUNCTION(BlueprintCallable, Category = "Party")
	void RequestCast(AS1PartyCompanion* InActor, int32 InSlot, FVector InTarget);
	void RequestCancelCast(AS1PartyCompanion* InActor);
	bool SelectUnderCursor();
	AActor* GetSelectedTarget() const;
	void ToggleCursor();
	void BeginCameraLook();
	void EndCameraLook();
	void CloseMenu();
	void ShowMemberMenu(int64 InMemberId);
	void RequestPortalFollow(const FVector& InDestination);
	void RespondPortalFollow(bool InAccept);
	TArray<FS1PartyMember> GetPartyMembers() const;

	int64 GetLocalId() const
	{
		return LocalId;
	}

	bool IsCursorMode() const
	{
		return CursorMode;
	}

	UPROPERTY(EditAnywhere, Category = "Party|AI") float FollowRadius = 1200.f;
	UPROPERTY(EditAnywhere, Category = "Party|AI") float CombatRadius = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Party|AI") float SkillInterval = 3.5f;
	UPROPERTY(Transient) TMap<int64, FS1PartyMember> Members;

private:
	void Send(Protocol::C_PARTY_REQUEST& InPacket);
	void RefreshHUD();
	UPROPERTY(Transient) TMap<int64, TObjectPtr<AS1PartyCompanion>> Companions;
	UPROPERTY(Transient) TObjectPtr<US1PartyMenu> Menu;
	TWeakObjectPtr<class UInputComponent> BoundInput;
	int64 LocalId = 0;
	int64 PendingInviter = 0;
	uint64 PendingPortalInvite = 0;
	TMap<int64, uint64> AppliedPortalTransfers;
	UPROPERTY() TObjectPtr<class UDesertPortalPrompt> PortalPrompt;
	float SyncTimer = 0.f;
	float ConnectTimer = 0.f;
	bool Registered = false;
	bool CursorMode = true;
	FVector LastMarkerPosition = FVector(UE_BIG_NUMBER);
	FVector2D SavedCursorPosition = FVector2D::ZeroVector;
	UPROPERTY(VisibleInstanceOnly) TWeakObjectPtr<AActor> SelectedTarget;
	UPROPERTY(Transient) TObjectPtr<class UDecalComponent> TargetMarker;
};
