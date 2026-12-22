from PIL import Image, ImageDraw
import os, math, random

OUT = r'Scripts/ui_tex'
os.makedirs(OUT, exist_ok=True)
SS = 4

def rgba(hexstr, a=255):
    h = hexstr.lstrip('#')
    return (int(h[0:2],16), int(h[2:4],16), int(h[4:6],16), a)

def rounded_mask(size, radius):
    w,h = size
    m = Image.new('L', (w*SS, h*SS), 0)
    d = ImageDraw.Draw(m)
    d.rounded_rectangle([0,0,w*SS-1,h*SS-1], radius=radius*SS, fill=255)
    return m

def draw_round_rect(size, radius, fill, border=None, border_w=1, inset=0, top_highlight=None, dashed=False):
    w,h = size
    W,H = w*SS, h*SS
    im = Image.new('RGBA', (W,H), (0,0,0,0))
    d = ImageDraw.Draw(im)
    i = inset*SS
    box = [i, i, W-1-i, H-1-i]
    if dashed and border:
        # fill first
        d.rounded_rectangle(box, radius=max(1,radius*SS-i), fill=fill)
        # dashed inner border, keep solid rounded corners
        bw = max(1, int(border_w*SS))
        col = border
        x0,y0,x1,y1 = [v/SS for v in box]
        def dash_line(p0, p1):
            dx,dy = p1[0]-p0[0], p1[1]-p0[1]
            L = math.hypot(dx,dy)
            if L <= 0: return
            ux,uy = dx/L, dy/L
            t = 0.0
            on = 5.0; off = 4.0
            while t < L:
                t2 = min(L, t+on)
                d.line([((p0[0]+ux*t)*SS, (p0[1]+uy*t)*SS), ((p0[0]+ux*t2)*SS, (p0[1]+uy*t2)*SS)], fill=col, width=bw)
                t += on+off
        r = radius
        off = 0.5
        # straight edges (leave corners to arcs)
        dash_line((x0+r, y0+off), (x1-r, y0+off))
        dash_line((x0+r, y1-off), (x1-r, y1-off))
        dash_line((x0+off, y0+r), (x0+off, y1-r))
        dash_line((x1-off, y0+r), (x1-off, y1-r))
        # corners: solid arcs
        arc_box = [x0, y0, x0+2*r, y0+2*r]
        d.arc([(x0)*SS,(y0)*SS,(x0+2*r)*SS,(y0+2*r)*SS], 180, 270, fill=col, width=bw)
        d.arc([(x1-2*r)*SS,(y0)*SS,(x1)*SS,(y0+2*r)*SS], 270, 360, fill=col, width=bw)
        d.arc([(x0)*SS,(y1-2*r)*SS,(x0+2*r)*SS,(y1)*SS], 90, 180, fill=col, width=bw)
        d.arc([(x1-2*r)*SS,(y1-2*r)*SS,(x1)*SS,(y1)*SS], 0, 90, fill=col, width=bw)
    else:
        d.rounded_rectangle(box, radius=max(1,radius*SS-i), fill=fill)
        if border:
            d.rounded_rectangle(box, radius=max(1,radius*SS-i), outline=border, width=max(1,int(border_w*SS)))
        if top_highlight:
            hi = [i+int(2*SS), i+int(1*SS), W-1-i-int(2*SS), H-1-i-int(2*SS)]
            d.rounded_rectangle(hi, radius=max(1,(radius-1)*SS-i), outline=top_highlight, width=max(1,int(0.8*SS)))
    im = im.resize((w,h), Image.LANCZOS)
    # clip to mask (applied after downsample for crispness)
    mask = rounded_mask((w,h), radius-inset).resize((w,h), Image.LANCZOS)
    # inset mask if needed
    if inset:
        mask = Image.new('L', (w,h), 0)
        mm = Image.new('L', ((w-2*inset)*SS, (h-2*inset)*SS), 0)
        ImageDraw.Draw(mm).rounded_rectangle([0,0,(w-2*inset)*SS-1,(h-2*inset)*SS-1], radius=(radius-inset)*SS, fill=255)
        mm = mm.resize((w-2*inset,h-2*inset), Image.LANCZOS)
        mask.paste(mm, (inset,inset))
    out = Image.new('RGBA', (w,h), (0,0,0,0))
    out.paste(im, (0,0), mask)
    return out

def save(im, name):
    p = os.path.join(OUT, name + '.png')
    im.save(p)
    print('wrote', p, im.size)

# ---- palette
PANEL_FILL = rgba('#22271F', 248)
PANEL_BORDER = rgba('#495240', 255)
PANEL_HI = (255,255,255,13)
CARD_FILL = rgba('#E8E1D0', 255)
CARD_BORDER = rgba('#CEC4AF', 255)
CARD_HI = (255,255,255,95)
CARD_HOVER_FILL = rgba('#F4EEE1', 255)
CARD_HOVER_BORDER = rgba('#D28B49', 255)
CARD_EQ_FILL = rgba('#EFE6D3', 255)
CARD_EQ_BORDER = rgba('#BB5B35', 255)
TOOLTIP_FILL = rgba('#151813', 250)
TOOLTIP_BORDER = rgba('#58614F', 255)
ROW_FILL = rgba('#2D3429', 255)
ROW_BORDER = rgba('#46503F', 255)
ROW_EMPTY_FILL = rgba('#1D221B', 225)
ROW_EMPTY_BORDER = rgba('#444D3D', 255)
TILE_FILL = rgba('#E7E0CF', 255)
TILE_BORDER = rgba('#C9BFA9', 255)
TILE_EMPTY_FILL = rgba('#252B22', 255)
TILE_EMPTY_BORDER = rgba('#4A5342', 255)
STAMP_FILL = rgba('#B65832', 255)
STAMP_BORDER = rgba('#D98355', 255)

save(draw_round_rect((96,96), 20, PANEL_FILL, PANEL_BORDER, 1, 0, PANEL_HI), 'T_UI_Panel')
save(draw_round_rect((96,96), 12, CARD_FILL, CARD_BORDER, 1, 0, CARD_HI), 'T_UI_Card')
save(draw_round_rect((96,96), 12, CARD_HOVER_FILL, CARD_HOVER_BORDER, 2, 0, (255,255,255,120)), 'T_UI_CardHover')
save(draw_round_rect((96,96), 12, CARD_EQ_FILL, CARD_EQ_BORDER, 2, 0, (255,255,255,105)), 'T_UI_CardEquipped')
save(draw_round_rect((96,96), 12, CARD_HOVER_FILL, CARD_HOVER_BORDER, 2, 0, (255,255,255,120)), 'T_UI_CardEquippedHover')
save(draw_round_rect((64,64), 10, TILE_FILL, TILE_BORDER, 1, 0, (255,255,255,80)), 'T_UI_IconTile')
save(draw_round_rect((64,64), 10, TILE_EMPTY_FILL, TILE_EMPTY_BORDER, 1.25, 0, None, dashed=True), 'T_UI_IconTileEmpty')
save(draw_round_rect((96,96), 14, ROW_FILL, ROW_BORDER, 1, 0, (255,255,255,16)), 'T_UI_RowFilled')
save(draw_round_rect((96,96), 14, ROW_EMPTY_FILL, ROW_EMPTY_BORDER, 1.25, 0, None, dashed=True), 'T_UI_RowEmpty')
save(draw_round_rect((96,96), 16, TOOLTIP_FILL, TOOLTIP_BORDER, 1, 0, (255,255,255,18)), 'T_UI_Tooltip')
save(draw_round_rect((64,64), 10, rgba('#2C3328'), rgba('#4C5643'), 1, 0, (255,255,255,15)), 'T_UI_Button')
save(draw_round_rect((64,64), 10, rgba('#374030'), rgba('#7C876F'), 1, 0, (255,255,255,25)), 'T_UI_ButtonHover')
save(draw_round_rect((64,64), 10, rgba('#20261D'), rgba('#5B6552'), 1, 0, None), 'T_UI_ButtonPressed')
save(draw_round_rect((64,64), 10, rgba('#252A22'), rgba('#394134'), 1, 0, None), 'T_UI_ButtonDisabled')
save(draw_round_rect((64,64), 18, rgba('#131711', 222), rgba('#3E4639', 255), 1, 0, (255,255,255,10)), 'T_UI_HintPill')
save(draw_round_rect((64,64), 5, STAMP_FILL, STAMP_BORDER, 1, 0, (255,255,255,60)), 'T_UI_Stamp')
save(draw_round_rect((32,32), 10, (255,255,255,255), None, 0, 0, None), 'T_UI_Pill')
# soft edge highlight overlay for right panel bottom? not needed

# empty mark texture not needed (text)
print('done')
