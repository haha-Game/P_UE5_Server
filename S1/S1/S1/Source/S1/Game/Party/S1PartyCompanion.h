#pragma once
#include "CoreMinimal.h"
#include "Game/S1Player.h"
#include "AIController.h"
#include "Game/NetworkMotionBuffer.h"
#include "BehaviorTree/BTTaskNode.h"
#include "S1PartyCompanion.generated.h"

class UAnimSequence;
class US1SkillComponent;
class UTextRenderComponent;
struct FS1PartyMember;

UCLASS()

class S1_API AS1PartyCompanion : public AS1Player
{
	GENERATED_BODY()
public:
	AS1PartyCompanion();
	void Configure(const FS1PartyMember& InMember, bool InSimulate);
	virtual void Tick(float DeltaSeconds) override;
	void Think(float DeltaSeconds);
	void ApplyArenaMotion(const FVector& InPosition, float InYaw, bool InTeleport, bool InActive);
	void CastApproved(int32 InSlot, const FVector& InTarget);
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Party") int64 PartyActorId = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Party") int64 LeaderId = 0;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Party") int32 Skin = 1;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Party") bool Simulate = false;
	FVector RemoteLocation = FVector::ZeroVector;
	float RemoteYaw = 0.f;
	UPROPERTY(VisibleAnywhere) TObjectPtr<US1SkillComponent> Skills;

private:
	UPROPERTY() TArray<TObjectPtr<USkeletalMesh>> SkinMeshes;
	UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Idles;
	UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Moves;
	UPROPERTY() TObjectPtr<UAnimSequence> Playing;
	UPROPERTY() TSubclassOf<UAnimInstance> LocomotionClass;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Nameplate;

	struct FArenaMotionSample
	{
		double Time = 0;
		FVector Position = FVector::ZeroVector;
		float Yaw = 0;
	};

	TArray<FArenaMotionSample> ArenaSamples;
	FNetworkMotionBuffer FieldMotion;
	FNetworkGroundPresentation FieldGround;
	int32 NextSkill = 0;
	float DecisionTimer = 0.f;
	float CastTimer = 2.f;
	float StuckTime = 0.f;
	FVector LastLocation = FVector::ZeroVector;
	FVector Home = FVector::ZeroVector;
	TWeakObjectPtr<AActor> Target;
};

UCLASS()

class S1_API AS1PartyAIController : public AAIController
{
	GENERATED_BODY()
protected:
	virtual void OnPossess(APawn* InPawn) override;
};

UCLASS()

class S1_API US1PartyBehaviorTask : public UBTTaskNode
{
	GENERATED_BODY()
public:
	US1PartyBehaviorTask();
	virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
	virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
