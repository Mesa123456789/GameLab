#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ScrubbyTheaterGenerator.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTheaterBuilt,int32,Seed);

UCLASS(Blueprintable)
class SCRUBBYBOOGAME_API AScrubbyTheaterGenerator : public AActor
{
    GENERATED_BODY()
public:
    AScrubbyTheaterGenerator();
    virtual void PreInitializeComponents() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    /** Zero chooses a fresh layout each round. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    int32 FixedSeed=0;
    /** Preview and verified fallback layout. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    int32 PreviewSeed=1;
    /** Extra Delaunay edge probability. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater",meta=(ClampMin="0",ClampMax="1"))
    float ExtraLinkChance=.125f;
    /** Minimum number of unique passage tiles. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    int32 MinPassageCells=26;
    /** Maximum dead ends. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    int32 MaxDeadEnds=3;
    /** Limit retries before using the preview seed. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater",meta=(ClampMin="1",ClampMax="100"))
    int32 Attempts=20;
    /** Floor, plaster, wood, accent. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    TArray<TObjectPtr<UMaterialInterface>> Palette;
    /** Draw triangulation in cyan and spanning tree in orange. */
    UPROPERTY(EditAnywhere, Category="ScrubbyBoo|Theater")
    bool bDebugLayout=false;
    /** Server-selected seed after validation. */
    UPROPERTY(ReplicatedUsing=OnRep_LayoutSeed, BlueprintReadOnly, Category="ScrubbyBoo|Theater")
    int32 LayoutSeed=0;
    /** Named world-space anchors for room gameplay. */
    UPROPERTY(BlueprintReadOnly,Transient,Category="ScrubbyBoo|Theater")
    TMap<FName,FVector> Anchors;
    /** Geometry and marker positions are ready. */
    UPROPERTY(BlueprintAssignable,Category="ScrubbyBoo|Theater")
    FTheaterBuilt OnTheaterBuilt;
    /** Rebuild the editor preview. */
    UFUNCTION(CallInEditor, BlueprintCallable, Category="ScrubbyBoo|Theater")
    void PreviewLayout();
    /** Check 100 consecutive starting seeds. */
    UFUNCTION(CallInEditor,Category="ScrubbyBoo|Theater")
    void ValidateLayouts();
private:
    UPROPERTY()
    TObjectPtr<UStaticMesh> Block;
    UPROPERTY()
    TArray<TObjectPtr<class UInstancedStaticMeshComponent>> MeshGroups;
    UFUNCTION()
    void OnRep_LayoutSeed();
    int32 ResolveSeed(int32 First) const;
    void Build(int32 Seed);
};

