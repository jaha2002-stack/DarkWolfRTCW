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
constexpr bool cameraSpecular(bool classifiedMetal,bool firstPerson){return classifiedMetal && firstPerson;}
}
