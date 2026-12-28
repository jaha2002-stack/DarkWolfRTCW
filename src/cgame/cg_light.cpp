// cg_light.cpp
//

#include "cg_local.h"
#include "../game/dw_p02_static_light.h"

void CG_Light(centity_t* cent) {
	entityState_t *s1;

	s1 = &cent->currentState;
	const int route=(s1->pos.trType==TR_STATIONARY && s1->number>=0 && s1->number<MAX_GENTITIES)
        ? DW_StaticLight::encode(s1->number):DW_StaticLight::moving(s1->number);
    sys->R_AddLightToScene(cent->lerpOrigin, s1->light.lightRadius, s1->light.lightColor[0], s1->light.lightColor[1], s1->light.lightColor[2], route);
}

void CG_LightJunior(centity_t* cent) {

}