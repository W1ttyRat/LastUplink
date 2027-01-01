---
name: gun-modeling
description: Checklist and style keywords for making Last Uplink's 3D models in Blender for Unreal Engine 5.9. Use when designing, modelling, texturing, rigging, exporting or reviewing a gun, attachment, magazine, grenade, piece of gear or other prop.
---

# Gun and prop modelling

Work through the stages in order. Show the user renders at each STOP and wait for approval.
Numbers marked (start) are starting values for this project, not industry standards. Change them
here once testing shows better ones.

## Style keywords

**Aim for:** semi-realistic, grounded, functional, mechanically believable, chunky readable
silhouette, clear big/medium/small shapes, controlled bevels, machined metal, matte polymer,
subtle wear, restrained detail, one signature feature per gun.

**Avoid:** toy-like, sci-fi greebles, random panel lines, razor-sharp edges, melted or soft shapes,
uniform scratches, mirror-shiny metal, floating parts, unreadable clutter, real brand names, logos,
and exact copies of real guns or of another game's models.

## 1. Brief

- [ ] Role (pistol, SMG, rifle, shotgun...), its feel, and its place in the loser-gets-better-gear system.
- [ ] One signature twist that shows in the silhouette, not only in the texture.
- [ ] References from several angles: side, top, front, grip, inside mechanism, held in first person.
- [ ] Real overall length, barrel length and grip size written down in cm. Do not guess proportions.
- [ ] How it works: where rounds enter, what moves when firing, how it reloads, where cases eject.

## 2. Blockout

- [ ] Real-world scale, simple shapes only, every moving part already a separate object.
- [ ] Recognisable as a solid black side silhouette, and different from our other guns.
- [ ] Hand fits the grip, finger reaches the trigger, magazine fits its well, sights line up.
- [ ] Nothing that moves passes through another part over its full travel.
- [ ] Judge it from the player camera: first person FOV 70, and aiming down sights.
- [ ] Import the blockout into Unreal now and pass stage 6, before adding any detail.

**STOP:** show side, top, front, three-quarter, first person and aiming renders.

## 3. Model

Default method: mid-poly with real bevels and weighted normals. It needs no high-to-low bake and
can be scripted reliably. Use a high-poly bake only for shapes that bevels cannot do.

- [ ] Build it with a repeatable Blender Python script. Put dimensions in named values at the top.
- [ ] Bevel every visible edge. Large outer edges get wider bevels than small parts.
- [ ] Bevels wide enough to catch light at in-game size, not only in close-ups.
- [ ] No visible flat segments on barrels, muzzles, scopes and other round parts near the camera.
- [ ] Spend triangles on the silhouette and on what the player sees: rear, top, sights, grip side.
- [ ] Remove geometry that changes neither silhouette nor shading. Delete faces never seen, but
      check reload, inspect and dropped views first.
- [ ] Budget (start): pistol 15-25k triangles, long gun 25-45k, attachment 2-8k.
- [ ] Parts have believable thickness, gaps, seams, pins and screws where assembly needs them.
- [ ] Detail is grouped with calm areas between. Do not spread it evenly.
- [ ] No stray vertices, duplicate faces, flipped normals, zero-area faces or shading artefacts.

**STOP:** show untextured grey renders from the same cameras. Fix shape problems here, not in textures.

## 4. UVs and textures

- [ ] No unintended overlaps or stretching. Mirror only parts without text or unique wear.
- [ ] Even texel density within the gun. Parts close to the camera may get more, the far end less.
- [ ] One 4K set per gun as source (start), or 2K for small attachments.
- [ ] Base colour (sRGB), normal (DirectX style, green channel down), and packed occlusion,
      roughness, metallic (sRGB off). Write the channel order in the material name or notes.
- [ ] Metallic is 0 or 1 except for dirt and transitions. No lighting baked into base colour.
- [ ] Separate materials by roughness first: steel, aluminium, polymer, rubber and wood must be
      distinguishable without colour.
- [ ] Large, medium and fine roughness variation. No single flat value.
- [ ] Wear only where hands, holster, magazine and moving parts rub. Break up generated edge wear
      with a mask so it is not on every edge.
- [ ] Invented markings only, and readable text is never mirrored.

## 5. Parts, bones and sockets

Names follow Epic's sample pistol in the UE 5.9 template, so its blueprints and animations are a guide.

- [ ] Bones: `Root`, `Grip`, `Trigger`, `Magazine`, `Slide`, `Barrel`. Add `Bolt`, `Hammer` and
      similar only if that part moves.
- [ ] Each pivot sits on the real axis: trigger pin, hinge, slide rail. Slides move along one axis.
- [ ] Rigid parts are weighted 100% to one bone.
- [ ] Gun origin sits at the grip. The template attaches it to the hand socket `HandGrip_R`.
- [ ] Sockets: `Muzzle` at the barrel tip pointing out of the barrel. Add as needed: `Eject`,
      `Sight`, `Grip_L`, and attachment points.
- [ ] Magazine is a complete model with its hidden top, since it is visible during reload.

## 6. Export and Unreal check

- [ ] Transforms applied: object scale 1, rotation 0. Correct size in cm after import.
- [ ] Every bone has scale 1 in Unreal. Blender armatures often import with an extra root bone at
      scale 100. Fix it in the scene units or export, never by scaling the asset in Unreal.
- [ ] Same forward direction as the template's `SKM_Pistol` when put in the same hand socket.
- [ ] Skeletal mesh `SKM_`, skeleton `SK_`, static mesh `SM_`, textures `T_`, materials `M_`/`MI_`.
- [ ] Works as `FirstPerson` (own view) and `WorldSpaceRepresentation` (seen by others).
- [ ] No clipping into the camera at first person scale 0.6, especially on long guns.
- [ ] Simple collision for the dropped version, and LODs or Nanite for the third person version.
- [ ] Keep the `.blend`, the script and the source textures, not only the FBX.

## 7. Final review

- [ ] Checked in the real map, in bright and dark areas, while idle, firing, reloading and aiming.
- [ ] Sights are clear and the gun does not block too much of the screen.
- [ ] Another player can tell which gun it is at 20 m (start).
- [ ] It looks like part of the same set as our other guns.
- [ ] Report triangle count, texture sizes and any unchecked item. Never call it finished from a
      Blender render alone.

**STOP:** show in-engine screenshots.

## Other props

Use the same stages, but skip bones if nothing moves. Spend triangles and texture size according to
how close the player gets. Reuse materials across props.

## Sources

- https://discover.therookies.co/2019/02/13/guide-to-creating-killer-fps-guns/
- https://cubebrush.co/blog/fps-weapon-creation-how-to-match-aaa-standards
- https://80.lv/articles/breakdown-how-to-make-a-weapon-look-realistic-and-eye-catching
- https://dev.epicgames.com/documentation/en-us/unreal-engine/first-person-rendering
- https://dev.epicgames.com/documentation/en-us/unreal-engine/fbx-static-mesh-pipeline-in-unreal-engine
- https://forums.unrealengine.com/t/blender-to-ue-5-8-extra-root-bone-at-scale-100-is-renaming-the-armature-enough/2886290
- UE 5.9 `TP_FirstPerson` template: `Variant_Shooter` source and sample weapon assets
