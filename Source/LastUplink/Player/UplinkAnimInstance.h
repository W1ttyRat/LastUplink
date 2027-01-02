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
	/** For the first person arms: plays just this clip, over the given time or at its own speed if that is 0 */
	void PlayClip(UAnimSequenceBase* Clip, bool bLoop, float Seconds = 0.f);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
