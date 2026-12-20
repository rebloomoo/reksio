// every part of a save state this build writes, in load order (state/registry.h). a new _state.cpp adds its register
// function here; a game's own goes inside that game's #ifdef, as game.cpp lists the rows
#include "engine/state/registry.h"

namespace bloomoo::engine::state {

// state/savestate.cpp
void registerHeadState(Registry& r);
void registerObjectSections(Registry& r);
void registerGameSection(Registry& r);
// engine/runtime_state.cpp
void registerEngineStateFirst(Registry& r);
void registerEngineStateLast(Registry& r);
void registerClockState(Registry& r);
void registerAudioState(Registry& r);
// engine/timers_state.cpp, input_state.cpp, random.cpp
void registerTimerState(Registry& r);
void registerInputState(Registry& r);
void registerRandomState(Registry& r);
// the object types
void registerVariableState(Registry& r);
void registerBehaviourState(Registry& r);
void registerSceneState(Registry& r);
void registerMiscState(Registry& r);
void registerImageState(Registry& r);
void registerTimerObjectState(Registry& r);
// g1b object model: state/objectset.cpp, engine/trash_state.cpp, objects/object_state.cpp, classobj_state.cpp,
// condition_state.cpp
void registerObjectSet(Registry& r);
void registerTrashState(Registry& r);
void registerObjectModelState(Registry& r);
void registerClassState(Registry& r);
void registerConditionState(Registry& r);
// objects/net_state.cpp
void registerNetState(Registry& r);
// g2 graphics: state/pixels.cpp, objects/animo_state.cpp
void registerPixelState(Registry& r);
void registerAnimoState(Registry& r);
void registerUnitResourcesState(Registry& r);
void registerStaticFilterState(Registry& r);
// g1a collections
void registerCollectionsState(Registry& r);
void registerStructureState(Registry& r);
void registerDatabaseState(Registry& r);
void registerVectorState(Registry& r);
void registerQueueState(Registry& r);
void registerExpressionState(Registry& r);
void registerLinkState(Registry& r);
void registerIniViewState(Registry& r);
#ifdef BLOOMOO_HAS_risp
void registerTokenStateRisp(Registry& r);
#endif
// g3 sound: SOUND, SEQUENCE (and the UNIT and SNDP sections, which engine/runtime_state.cpp puts in their place)
void registerSequenceState(Registry& r);
void registerSoundState(Registry& r);
#ifdef BLOOMOO_HAS_risp
void registerUnitStateRisp(Registry& r);
#endif
// g4 input ui: objects/button_state.cpp, text_state.cpp, editbox_state.cpp, dialog_state.cpp, joystick_state.cpp,
// engine/keyboard_state_<game>.cpp
void registerButtonState(Registry& r);
void registerTextState(Registry& r);
void registerEditBoxState(Registry& r);
void registerDialogState(Registry& r);
void registerJoystickState(Registry& r);
void registerKeyboardStateRiwc(Registry& r);
void registerKeyboardStateRicRiu(Registry& r);
void registerKeyboardStateRisp(Registry& r);
// w1 types: objects/filter_state.cpp, pattern_state.cpp, scroll_state.cpp, path_state.cpp, vgo_state.cpp,
// grbuffer_state.cpp, canvasobj_state.cpp, movie_state.cpp, created_state.cpp (the makers of CREATEOBJECT's and
// @CREATE's objects)
void registerFilterState(Registry& r);
void registerPatternState(Registry& r);
void registerScrollState(Registry& r);
void registerPathState(Registry& r);
void registerVirtualGfxState(Registry& r);
void registerGrBufferState(Registry& r);
void registerCanvasObjectState(Registry& r);
void registerMovieState(Registry& r);
void registerCreatedState(Registry& r);
// w2 newton: objects/inertia_state_rikwa.cpp (INERTIA, the NEWT section, rikwa's GAME block and save point)
#ifdef BLOOMOO_HAS_rikwa
void registerInertiaStateRikwa(Registry& r);
#endif
// w3 ode: objects/world_state_riwc_ric.cpp (SEKA, ODEW), world_riwc_ric.cpp (the WORLD object's entry)
void registerWorldState(Registry& r);
void registerWorldObjectState(Registry& r);
// w6 sweep riu risp: objects/matrix_state_riu.cpp
#ifdef BLOOMOO_HAS_riu
void registerMatrixStateRiu(Registry& r);
#endif

void registerAll(Registry& r) {
    // sections
    registerHeadState(r);         // HEAD, CNVS
    registerEngineStateFirst(r);  // ENGN
    registerObjectSet(r);         // OSET (g1b object model)
    registerPixelState(r);        // PIXL (g2 graphics: read before the objects, written after them)
    registerObjectSections(r);    // VARS, OBJS
    registerTrashState(r);        // TRSH (g1b object model)
    // g1a collections
    registerLinkState(r);         // LINK: after VARS and OBJS
    registerIniViewState(r);      // INIV
    registerUnitResourcesState(r);  // URES (g2 graphics: the unit's list of players and CImages, after LINK)
    registerEngineStateLast(r);   // TREE, UNIT, SNDP, ANIM, COLL, CALL, GFX
#if defined(BLOOMOO_HAS_riwc) || defined(BLOOMOO_HAS_ric)
    registerWorldState(r);        // SEKA, ODEW (w3 ode: riwc's and ric's Sekai and its ode world, after the objects)
#endif
    registerTimerState(r);        // TIMR
    // w2 newton
#ifdef BLOOMOO_HAS_rikwa
    registerInertiaStateRikwa(r);  // NEWT, before GAME; and INERTIA, GAME inertia_rikwa
#endif
    registerGameSection(r);       // GAME
    registerInputState(r);        // INPT
    registerRandomState(r);       // RAND
    registerClockState(r);        // CLOK
    registerAudioState(r);        // AUDI
    // object types
    registerVariableState(r);
    registerBehaviourState(r);
    registerSceneState(r);
    registerMiscState(r);
    registerImageState(r);
    registerTimerObjectState(r);
    // g1b object model
    registerObjectModelState(r);
    registerClassState(r);
    registerConditionState(r);
    registerNetState(r);
    // g2 graphics
    registerAnimoState(r);
    registerStaticFilterState(r);  // STATICFILTER, CANVAS_OBSERVER
    // g1a collections
    registerCollectionsState(r);
    registerStructureState(r);
    registerDatabaseState(r);
    registerVectorState(r);
    registerQueueState(r);
    registerExpressionState(r);
#ifdef BLOOMOO_HAS_risp
    registerTokenStateRisp(r);
#endif
    // g3 sound
    registerSequenceState(r);
    registerSoundState(r);
#ifdef BLOOMOO_HAS_risp
    registerUnitStateRisp(r);
#endif
    // g4 input ui
    registerButtonState(r);
    registerTextState(r);
    registerEditBoxState(r);
    registerDialogState(r);
    registerJoystickState(r);
#ifdef BLOOMOO_HAS_riwc
    registerKeyboardStateRiwc(r);
#endif
#if defined(BLOOMOO_HAS_riwc) || defined(BLOOMOO_HAS_ric)
    registerWorldObjectState(r);  // w3 ode
#endif
#if defined(BLOOMOO_HAS_ric) || defined(BLOOMOO_HAS_riu)
    registerKeyboardStateRicRiu(r);
#endif
#ifdef BLOOMOO_HAS_risp
    registerKeyboardStateRisp(r);
#endif
    // w1 types
    registerFilterState(r);
    registerPatternState(r);
    registerScrollState(r);
    registerPathState(r);
    registerVirtualGfxState(r);
    registerGrBufferState(r);
    registerCanvasObjectState(r);
    registerMovieState(r);
    registerCreatedState(r);
    // w6 sweep riu risp
#ifdef BLOOMOO_HAS_riu
    registerMatrixStateRiu(r);
#endif
}

}
