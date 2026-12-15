#pragma once
namespace DW_VisualDefects {
constexpr unsigned ViewModelBit = 64u;
// Low bits 0..1: geometry; 2..5: material; 6: first-person view model.
// Bit 7 remains reserved; bits 8..15 belong to fixed-function fog.
constexpr unsigned pack(unsigned geometry,unsigned material,bool viewModel){
    return (geometry & 3u) | ((material & 15u) << 2u) | (viewModel ? ViewModelBit : 0u);
}
constexpr unsigned material(unsigned packed){return (packed >> 2u) & 15u;}
constexpr bool viewModel(unsigned packed){return (packed & ViewModelBit)!=0u;}
constexpr unsigned CutoutMetal=14u, PolishedDielectric=15u;
// Exact binary fractions preserve all original mode-3 thresholds and ABI.
constexpr float independentMode(unsigned mode){
    return mode<=4u?float(mode):(mode<=7u?3.0f+float(mode-4u)*0.125f:0.0f);
}
constexpr bool cutoutProbe(unsigned geometry,unsigned material,bool firstPerson){
    return geometry!=2u && material==CutoutMetal && !firstPerson;
}
// The two remaining material slots fit the existing four-bit contract.
constexpr unsigned refine(unsigned prior,bool alphaTest,bool environment,bool polishedFamily,bool opaqueCandidate){
    return (prior==5u && alphaTest)?CutoutMetal:
        ((prior==1u || prior==2u) && !alphaTest && environment && polishedFamily && opaqueCandidate)?PolishedDielectric:prior;
}
constexpr bool cameraSpecular(bool classifiedMetal,bool firstPerson,bool cutout=false){
    return classifiedMetal && (firstPerson || !cutout);
}
constexpr bool cutoutAngularSpecular(bool classifiedMetal,bool firstPerson,bool cutout){
    return classifiedMetal && !firstPerson && cutout;
}
}
