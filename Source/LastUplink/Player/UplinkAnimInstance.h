// Animates the player model in code: blends the walking, idle and reload clips, and poses crouching, lying down, aiming and recoil on top.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "UplinkAnimInstance.generated.h"

class UAnimSequenceBase;

UCLASS(Transient)
class LASTUPLINK_API UUplinkAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** For the first person arms: loops just this clip */
	void PlayClip(UAnimSequenceBase* Clip);
	/** For the first person arms: moves the left shoulder and hand away from the clip's pose, in the mesh's space */
	void MoveLeftArm(const FVector& Shoulder, const FVector& Hand);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
