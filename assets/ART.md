[![Quake 4 Reborn — back to the README](../docs/media/masthead.svg)](../README.md)

# Artwork and credits

The [wordmark](logo.png) and [Q4 emblem](emblem.png) use original vector lettering. The Windows icon has a separate drawing for 16, 20 and 24 px. [The design source](../tools/logo.py) produces all three. See the [export instructions](../CONTRIBUTING.md#the-pictures-in-the-readme) to rebuild them.

The launcher uses Orbitron, Rajdhani and Share Tech Mono under the SIL Open Font License 1.1. The [font directory](fonts) includes their licence texts.

## The field terminal

[![A rugged field terminal with the launcher on its screen, in front of a window with a burning eclipse](../docs/media/social-preview.jpg)](../docs/media/cover.svg)

The [README cover](../docs/media/cover.svg) and the [social card](../docs/media/social-preview.jpg) show a machine that exists only as code. [One Python script](../tools/docs/terminal.py) builds the console, its keyboard, the crates and the window in Blender, without downloaded models or textures. It renders the scene once for each of five launcher screens. [The media generator](../tools/docs/make_media.py) then adds the lettering, the scan line and the sparks.

The view outside the window is the [eclipse panorama](eclipse.png). It was generated with the built-in OpenAI image generation tool, using [the original marine](marine.png) as the design reference.

<details>
<summary><b>Panorama prompt</b></summary>

> Use case: stylized-concept
>
> Asset type: a new superwide cinematic panoramic illustration for the Quake 4 Reborn launcher repository and social card, 2:1 horizontal wide composition. Full bleed artwork only. No logo or typography.
>
> The provided launcher painting is a visual reference for armor design and palette only. Make a completely new scene and silhouette. The same anonymous, helmeted space marine is now seen from BEHIND, his scratched olive-armored shoulders and back in the foreground at the far RIGHT, head turned left in strong profile with one sliver of acid-green visor glowing. Capture the moment he first beholds an alien metropolis from a high ridge. Heavy curved pauldron, black ribbed hoses, subtle green equipment lights, grimy chipped metal with stunning fine tactile detail. Torso and helmet only. No weapon. No game logos or symbols. The medium closeup helmet sits at 80 percent across and 38 percent down the frame with generous space above. Crop his shoulder at right.
>
> An enormous industrial alien ring in the distant ash sky frames a white-hot burnt orange eclipsed sun, behind impossible gothic refinery spires. Distinct spiked, broken mechanical architecture around the distant ring, chains and cables, industrial fire, sparks and silhouettes of a few small dropships in the distance. The luminous ring is visible at about 63 percent across, to the left of the marine, so it is a dramatic second focal point. Deep perspective, enormous scale, sharp rim lighting through atmospheric smoke. The darkness of the olive armor pops against the incandescent amber backlight. Strong military sci-fi horror, lavish 2005 PC game box art with modern photorealistic concept illustration craftsmanship.
>
> CRITICAL negative space: keep entire LEFT 48 percent much darker and very quiet, blackened industrial ruins fading into shadow and deep dirty olive smoke for an overlaid logo to be added later. Keep all vivid light and action in the right half, center the eclipse at x=63%, y=40%. Top and bottom will be slightly cropped for wide banners. Controlled values, smoky blacks, tarnished greens, amber fire, haunting. No writing, no text, no HUD, no branding, no frame, no recognizable copyrighted characters.

</details>

## Launcher artwork

[The marine illustration](marine.png) was created with the built-in OpenAI image generation tool without reference images or game artwork. Home, first-run setup and the documentation header use this illustration. The executable embeds it as IDR_MARINE.

The launcher anchors the crop near the helmet. Keep the left side clear for the wordmark and controls. The native decoder accepts non-interlaced 8-bit PNGs: RGB, RGBA, greyscale with or without alpha, and palette.

<details>
<summary><b>Marine prompt</b></summary>

> Use case: stylized-concept
> Asset type: widescreen 16:9 full bleed background key art for a Windows game launcher. Landscape, 2048x1152.
> Create a stunning ORIGINAL cinematic military sci-fi illustration with the mood of Quake 4's gritty 2005 industrial alien war. High end AAA pre-rendered box art, tactile photoreal hard surface materials, chiaroscuro. No actual characters, symbols or assets from existing games. A single imposing anonymous battle-worn heavy space marine in three-quarter profile, upper torso, his helmet turned to look down and left. Distinctive heavy thick segmented scratched olive-drab metal plated armor, huge curved pauldron on the right, bulky exposed neck hydraulics, ribbed black tubes. Fully enclosed ominous hard edged helmet with a short brow over two razor thin glowing acid green slit optics and a mechanical black respirator mask, worn and detailed with paint chips. No exposed skin. Dark shadows. Brilliant amber rim light from distant industrial fires outlines his silhouette. In the background, an immense brutal alien refinery with spiked towers, exhaust stacks and suspended cables fading into a smoky ash sky, toxic green haze against smouldering orange furnace fire, delicate sparks and atmospheric depth.
> CRITICAL composition: place the whole marine entirely in the RIGHT 45% of the frame. Helmet center at x=73 percent, y=35 percent. Leave headroom above helmet. Head occupies a third of the picture height, shoulder cropped by the right edge, bottom fades to black. Left half is quiet, shadowy black-green negative space with faint distant silhouettes in the smoke. Brightest warm glow BEHIND the head on the right. Dark cinematic black vignette at edges. Controlled palette of oily black, gunmetal, desaturated army green and intense points of molten amber. No weapons. No lettering, logos, text, interface elements or borders.

</details>

## The freight bay

[![The setting previews: a freight bay drawn with and without a setting](../docs/media/screens/previews.gif)](../docs/media/screens/previews.gif)

The room behind the setting previews isn't a picture either. [The launcher's own renderer](../src/gfx/scene.cpp) draws its walls, crates, cables and light on the processor, every time a setting changes. It uses no texture from the game or anywhere else. The sample saves and screenshots in the documentation show the same room.

## Screenshots

The screenshots and recordings show the actual launcher in its documentation mode, with a fictional PC, a sample installation and a code-drawn settings backdrop. For players, the launcher reads the rotating backgrounds, crosshairs and default bindings from their own copy of Quake 4. The repository contains no game files.
