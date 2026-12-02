/*
 * This file registers the FreeType modules compiled into the library.
 *
 * sgl: minimal set for TrueType/OpenType-CFF, grayscale rasterization and
 * hinting. Drivers for Type1, CID, PFR, BDF, PCF, Windows FNT, SVG, SDF,
 * gzip/lzw/bzip2, HarfBuzz and HVF are intentionally disabled.
 */

FT_USE_MODULE( FT_Module_Class, autofit_module_class )
FT_USE_MODULE( FT_Driver_ClassRec, tt_driver_class )
FT_USE_MODULE( FT_Driver_ClassRec, cff_driver_class )
FT_USE_MODULE( FT_Module_Class, psaux_module_class )
FT_USE_MODULE( FT_Module_Class, psnames_module_class )
FT_USE_MODULE( FT_Module_Class, pshinter_module_class )
FT_USE_MODULE( FT_Module_Class, sfnt_module_class )
FT_USE_MODULE( FT_Renderer_Class, ft_smooth_renderer_class )
FT_USE_MODULE( FT_Renderer_Class, ft_raster1_renderer_class )

/* EOF */
