#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Game/Combat/S1Profession.h"
#include "S1SkillComponent.generated.h"

class UInputComponent;
class UMaterialInterface;
class UTexture2D;
class UStaticMesh;
class UStaticMeshComponent;
class UAnimInstance;
class UMaterialInstanceDynamic;
class US1OriginalVfxSet;

USTRUCT(BlueprintType)

struct FS1SkillDefinition
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Damage = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Cooldown = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float ManaCost = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Speed = 1600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Radius = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float BlastRadius = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Range = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 HitCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float HitInterval = .18f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<US1OriginalVfxSet> OriginalVfx;
};

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))

class S1_API US1SkillComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	US1SkillComponent();
	uint64 NetworkProjectileId = 0;
	static void ConfirmProjectileImpact(UWorld* InWorld, uint64 InId, const FVector& InPoint);
	void BindInput(UInputComponent* InInput);
	void SelectTarget();
	void CancelCast();
	void BeginNetworkCast(int32 InSlot, AActor* InTarget);
	void ReleaseNetworkCast(const FVector& InPoint);
	void CancelNetworkCast();
	void ApplyNetworkCooldown(int32 InSlot, float InSkillRemaining, float InGlobalRemaining);
	void ShowCastFailure(const FString& InReason);
	void CastArenaSkill(int32 InSlot, AActor* InTarget);
	UFUNCTION(BlueprintPure) bool IsCasting() const;

	UFUNCTION(BlueprintPure) float GetCastDuration() const
	{
		return CastDuration;
	}

	UFUNCTION(BlueprintPure) float GetCastRemaining() const;
	UFUNCTION(BlueprintCallable) bool TryCast(int32 InSlot);
	void CastAtTarget(int32 InSlot, const FVector& InTarget, bool InApplyDamage);
	// Skin IDs follow the existing custom party packet: Apple 0, Rabbit 1, Banana 2, Tree 3.
	UFUNCTION(BlueprintCallable) void ConfigureProfession(int32 InSkin);

	UFUNCTION(BlueprintPure) int32 GetProfession() const
	{
		return S1ProfessionIndex(Profession);
	}

	UFUNCTION(BlueprintPure) ES1Profession GetProfessionType() const
	{
		return Profession;
	}

	UFUNCTION(BlueprintCallable) void SetProfession(ES1Profession InProfession)
	{
		ConfigureProfession(S1ProfessionIndex(InProfession));
	}

	UFUNCTION(BlueprintPure) float GetCombatRange() const;
	UFUNCTION(BlueprintPure, Category = "Combat|Targeting")
	bool IsTargetInSkillRange(AActor* InTarget, int32 InSlot) const;
	UFUNCTION(BlueprintCallable) void CastApprovedAtTarget(int32 InSlot, const FVector& InTarget, bool InApplyDamage);
	float GetProfessionAnimationTime(float InAge) const;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skills") TArray<FS1SkillDefinition> Skills;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Skills") float Mana = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skills") float MaxMana = 400.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Skills") float ManaRegeneration = 18.f;
	UFUNCTION(BlueprintPure) float GetCooldownRemaining(int32 InSlot) const;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Casting") float LastCastStart = -100.f;
	UPROPERTY(EditDefaultsOnly, Category = "Casting") TObjectPtr<UStaticMesh> StaffMesh;
	UPROPERTY(EditDefaultsOnly, Category = "Casting") TSubclassOf<UAnimInstance> CastLayerClass;
	UPROPERTY(EditDefaultsOnly, Category = "Casting") FRotator StaffGripRotation = FRotator(26, 165, -166);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Staff;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
							   FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool NetworkCast = false;
	bool NetworkRelease = false;
	UPROPERTY(VisibleInstanceOnly) ES1Profession Profession = ES1Profession::Mage;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Offhand;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Quiver;
	UPROPERTY() TArray<FS1SkillDefinition> MageSkills;
	void EquipProfession();
	void UpdateNockedArrows();
	FVector GetArrowLaunchOrigin() const;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> NockedArrows;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> NockedArrowMaterial;
	void ReleaseProfessionSkill();
	TArray<float> ReadyTimes;
	float GlobalReadyTime = 0;
	float CastDuration = .42f;
	bool RequiresTarget = false;
	bool PendingCastCost = false;
	bool ArenaApprovedCast = false;
	bool ApprovedAICast = false;
	FVector CastStartLocation = FVector::ZeroVector;
	bool HasCastMovement() const;
	UPROPERTY() TObjectPtr<class UWidgetComponent> CastDisplay;
	void ReleaseCast();
	void HideCastDisplay();
	FTimerHandle CastTimer;
	int32 PendingSlot = 0;
	FVector PendingTarget = FVector::ZeroVector;
	bool PendingApplyDamage = true;
	TWeakObjectPtr<AActor> PendingActor;
};
