//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =======
//
// Purpose: See notes below
//
//=============================================================================

#include "materialobjects/materialobjects.h"
#include "datamodel/dmelementfactoryhelper.h"

// YOU MUST INCLUDE THIS FILE INTO ANY PROJECT WHICH USES THE materialobjects.lib FILE
// This hack causes the class factories for the element types to be imported into the compiled code...

// Material types
USING_ELEMENT_FACTORY( DmeSheetSequence );
USING_ELEMENT_FACTORY( DmeSheetSequenceFrame );
USING_ELEMENT_FACTORY( DmeSheetSequenceEntry );
USING_ELEMENT_FACTORY( DmeAmalgamatedTexture );

//FIXME: Remove!
USING_ELEMENT_FACTORY( DmeQuadV2 );
USING_ELEMENT_FACTORY( DmeQuadListV2 );
USING_ELEMENT_FACTORY( DmeQuadDocV2 );

USING_ELEMENT_FACTORY( DmeQuadV3 );
USING_ELEMENT_FACTORY( DmeQuadListV3 );
USING_ELEMENT_FACTORY( DmeQuadDocV3 );


