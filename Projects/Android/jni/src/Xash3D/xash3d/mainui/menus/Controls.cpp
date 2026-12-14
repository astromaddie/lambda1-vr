/*
Copyright (C) 1997-2001 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include <controls/CheckBox.h>
#include <controls/Slider.h>
#include "Framework.h"
#include "keydefs.h"
#include "Bitmap.h"
#include "PicButton.h"
#include "Action.h"
#include "YesNoMessageBox.h"
#include "MessageBox.h"
#include "Table.h"

#define ART_BANNER		"gfx/shell/head_controls"


class CMenuControllerModesModel : public CMenuBaseModel
{
public:
    void Update();
    int GetColumns() const { return 1; }
    int GetRows() const { return m_iNumModes; }
    const char *GetCellText(int line, int column) { return m_szModes[line]; }
private:
    int m_iNumModes;
    const char *m_szModes[8];
};

static class CMenuControls : public CMenuFramework
{
public:
	CMenuControls() : CMenuFramework("CMenuControls") { }

	void _Init();
    void _VidInit();
    void SetConfig( );
    void GetConfig( void );

private:
    void Cancel( void )
    {
        EngFuncs::CvarSetValue( "vr_control_scheme", prevMode );
        Hide();
    }
    
	CMenuBannerBitmap banner;

    CMenuCheckBox	hmdWalkDirection;
    CMenuCheckBox	mirrorWeapons;
    CMenuCheckBox	headTorch;
    CMenuCheckBox	reverseTorch;
    CMenuCheckBox	handModels;
    CMenuCheckBox	quickCrouchJump;
    CMenuCheckBox	useGesture;
    CMenuCheckBox	smoothTurn;
    CMenuSlider	snapTurnAngle;
#ifdef L1VR_NATIVE_FRAME
    CMenuSlider smoothTurnSpeed;

    void UpdateTurnSlider()
    {
        snapTurnAngle.SetVisibility( !smoothTurn.bChecked );
        smoothTurnSpeed.SetVisibility( smoothTurn.bChecked );
    }
#endif
    CMenuSlider useGestureBoundary;

    CMenuTable	controllerList;
    CMenuControllerModesModel controllerListModel;

    int prevMode;

} uiControls;


/*
=================
UI_Controls_Init
=================
*/
void CMenuControls::_Init( void )
{
	banner.SetPicture( ART_BANNER );

    controllerList.SetRect( 320, 230, -20, 200 );
    controllerList.SetupColumn( 0, "VR Controller Modes", 1.0f );
    controllerList.SetModel( &controllerListModel );

	AddItem( background );
	AddItem( banner );

    AddButton( "OK", "Apply changes and return to configuration menu", PC_OK, VoidCb( &CMenuControls::SetConfig ) );
	AddButton( "Cancel", "Return to configuration menu", PC_CANCEL,	VoidCb( &CMenuControls::Cancel ) );

    hmdWalkDirection.SetNameAndStatus( "HMD Oriented Movement Direction", "Check to enable Gaze based directional movement" );
    hmdWalkDirection.SetCoord( 320, 450 );
    hmdWalkDirection.LinkCvar( "vr_walkdirection" );

    quickCrouchJump.SetNameAndStatus( "Quick Crouch-Jump", "Check to enable quick Crouch-Jump (by double clicking jump)" );
    quickCrouchJump.SetCoord( 720, 450 );
    quickCrouchJump.LinkCvar( "vr_quick_crouchjump" );

    mirrorWeapons.SetNameAndStatus( "Mirror Weapon Models", "Check to mirror weapon models (for left-handed play to avoid seeing missing sides)" );
    mirrorWeapons.SetCoord( 320, 500 );
    mirrorWeapons.LinkCvar( "vr_mirror_weapons" );

    handModels.SetNameAndStatus( "Draw Hand Models", "Check to enable controllers rendered as hand models" );
    handModels.SetCoord( 720, 500 );
    handModels.LinkCvar( "vr_hand_model" );

    headTorch.SetNameAndStatus( "Head-based Torch", "Check to enable head-torch (Half-life & Blueshift only)" );
    headTorch.SetCoord( 320, 550 );
    headTorch.LinkCvar( "vr_headtorch" );

    useGesture.SetNameAndStatus( "Gesture Triggered Use", "Toggles triggering of use action by gesture" );
    useGesture.SetCoord( 720, 550 );
    useGesture.LinkCvar( "vr_gesture_triggered_use" );

    reverseTorch.SetNameAndStatus( "Reverse Torch Direction", "Check to reverse torch direction" );
    reverseTorch.SetCoord( 320, 600 );
    reverseTorch.LinkCvar( "vr_reversetorch" );

    smoothTurn.SetCoord( 720, 600 );
#ifdef L1VR_NATIVE_FRAME
    smoothTurn.SetNameAndStatus( "Smooth Turn", NULL );
    smoothTurn.onChanged = VoidCb( &CMenuControls::UpdateTurnSlider );

    smoothTurnSpeed.SetNameAndStatus( "Smooth Turn Speed  %.0f deg/s", NULL );
    smoothTurnSpeed.Setup( 30.0f, 360.0f, 5.0f );
    smoothTurnSpeed.SetCoord( 320, 750 );
    smoothTurnSpeed.SetSize( 520, 40 );
    smoothTurnSpeed.SetDrawValue( true );

    snapTurnAngle.SetNameAndStatus( "Snap Angle  %.0f deg", NULL );
#else
    smoothTurn.SetNameAndStatus( "Smooth Turn", "Toggles smooth turning" );
    smoothTurn.LinkCvar( "vr_smoothturn" );

    snapTurnAngle.SetNameAndStatus( "Snap/Smooth Turn:", "Controller turn angle per frame" );
    snapTurnAngle.onChanged = CMenuEditable::WriteCvarCb;
    snapTurnAngle.LinkCvar("vr_turn_angle");
#endif
    snapTurnAngle.Setup( 0.0, 90.0, 1.0f );
    snapTurnAngle.SetCoord( 320, 750 );
    snapTurnAngle.SetSize( 520, 40 );
    snapTurnAngle.SetDrawValue(true);

    useGestureBoundary.SetNameAndStatus( "Use Gesture Boundary", "Configures how far you need to reach to activate use gesture" );
    useGestureBoundary.Setup( 0.2, 0.5, 0.01f );
    useGestureBoundary.onChanged = CMenuEditable::WriteCvarCb;
    useGestureBoundary.SetCoord( 320, 850 );
    useGestureBoundary.SetSize( 520, 40 );
    useGestureBoundary.SetDrawValue(true);
    useGestureBoundary.LinkCvar("vr_use_gesture_boundary");

    AddItem( controllerList );
    AddItem( hmdWalkDirection );
    AddItem( quickCrouchJump );
    AddItem( mirrorWeapons );
    AddItem( headTorch );
    AddItem( reverseTorch );
    AddItem( handModels );
#ifdef L1VR_NATIVE_FRAME
    AddItem( smoothTurnSpeed );
#endif
    AddItem( snapTurnAngle );
    AddItem( smoothTurn );
    AddItem( useGesture );
    AddItem( useGestureBoundary );

}

void CMenuControls::_VidInit()
{
    prevMode = (int)EngFuncs::GetCvarFloat( "vr_control_scheme" );

#ifdef L1VR_NATIVE_FRAME
    // Reload even after Cancel or Back discarded unsaved changes.
    smoothTurn.LinkCvar( "vr_smoothturn" );
    smoothTurnSpeed.LinkCvar( "vr_smooth_turn_speed" );
    snapTurnAngle.LinkCvar( "vr_turn_angle" );
    UpdateTurnSlider();

    // The left-handed schemes are 10..13 in the config and 4..7 in the table.
    controllerList.SetCurrentIndex( prevMode >= 10 ? prevMode - 10 + 4 : prevMode );
#else
    if (prevMode > 10)
        prevMode = (prevMode-10) + 4;
    controllerList.SetCurrentIndex( prevMode );
#endif
}


/*
=================
UI_VidModes_SetConfig
=================
*/
void CMenuControls::SetConfig( )
{
    int index = controllerList.GetCurrentIndex();
    int mode = (index < 4) ? index : (index - 4) + 10;
    EngFuncs::CvarSetValue( "vr_control_scheme", mode );

    hmdWalkDirection.WriteCvar();
    quickCrouchJump.WriteCvar();
    mirrorWeapons.WriteCvar();
    headTorch.WriteCvar();
    reverseTorch.WriteCvar();
    handModels.WriteCvar();
#ifdef L1VR_NATIVE_FRAME
    smoothTurnSpeed.WriteCvar();
#endif
    snapTurnAngle.WriteCvar();
    smoothTurn.WriteCvar();
    useGesture.WriteCvar();
    useGestureBoundary.WriteCvar();

    // We're done now, just close
    Hide();
}
/*
=================
UI_VidModes_GetModesList
=================
*/
void CMenuControllerModesModel::Update( void )
{
    unsigned int i;

    m_szModes[0] = "Right Handed Default";
    m_szModes[1] = "Right Handed Alt 1 - Hold Y Button to open weapon selector";
    m_szModes[2] = "Right Handed Alt 2 - Movement & Button controls are switched hands";
    m_szModes[3] = "Right Handed One Controller - Flashlight control is on left-hand controller";
    m_szModes[4] = "Left Handed Default";
    m_szModes[5] = "Left Handed Alt 1 - Hold B Button to open weapon selector";
    m_szModes[6] = "Left Handed Alt 2 - Movement controls are switched hands";
    m_szModes[7] = "Left Handed One Controller - Flashlight is on right-hand controller";
    m_iNumModes = 8;
}
/*
=================
UI_Controls_Precache
=================
*/
void UI_Controls_Precache( void )
{
	EngFuncs::PIC_Load( ART_BANNER );
}

/*
=================
UI_Controls_Menu
=================
*/
void UI_Controls_Menu( void )
{
	uiControls.Show();
}
ADD_MENU( menu_controls, UI_Controls_Precache, UI_Controls_Menu );
