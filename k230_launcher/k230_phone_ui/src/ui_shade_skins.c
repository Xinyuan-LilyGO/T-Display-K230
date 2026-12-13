#define UI_THEME_IMPLEMENTATION
#include "ui_theme.h"
#include "ui_shade_skins.h"

int ui_shade_skin_active(void)
{
    return ui_theme_current()==UI_THEME_MARIO || ui_theme_current()==UI_THEME_MINECRAFT || ui_shade_skin_featured();
}
int ui_shade_skin_featured(void)
{
    return ui_theme_current()==UI_THEME_EVA || ui_theme_current()==UI_THEME_CHRISTMAS;
}
static int eva(void) { return ui_theme_current()==UI_THEME_EVA; }
uint32_t ui_shade_skin_ink(int muted)
{
    return eva()?(muted?0xC9BBDC:0xF5F0FA):(muted?0xC3D9CF:0xFFF9E6);
}
uint32_t ui_shade_skin_accent(int active)
{
    return eva()?(active?0xC4F45C:0xFFA45C):(active?0xA4DEB9:0xF1C778);
}
static int minecraft(void) { return ui_theme_current()==UI_THEME_MINECRAFT; }
static void rect(lv_layer_t *l,int x,int y,int w,int h,uint32_t color)
{
    if(w<=0 || h<=0)return;
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
    d.bg_color=lv_color_hex(color);d.bg_opa=255;
    lv_area_t a={x,y,x+w-1,y+h-1};lv_draw_rect(l,&d,&a);
}
static void grain(lv_layer_t *l,int x,int y,int w,int h,int step,uint32_t light,uint32_t dark)
{
    for(int j=0;j+6<h;j+=step)for(int i=0;i+6<w;i+=step) {
        unsigned n=(unsigned)(i*17+j*31+79);
        if(n%5==0 || n%7==0)rect(l,x+i,y+j,6+(n%3)*2,6+(n%2)*2,n%2?light:dark);
    }
}
static void bevel(lv_layer_t *l,int x,int y,int w,int h,uint32_t base,uint32_t edge,
                  uint32_t light,uint32_t dark,int rim)
{
    rect(l,x,y,w,h,edge);rect(l,x+2,y+2,w-4,h-4,base);
    rect(l,x+2,y+2,w-4,rim,light);rect(l,x+2,y+2,rim,h-4,light);
    rect(l,x+w-rim-2,y+rim+2,rim,h-rim-4,dark);
    rect(l,x+rim+2,y+h-rim-2,w-rim-4,rim,dark);
}
static void brick(lv_layer_t *l,int x,int y,int w,int h,uint32_t fill,uint32_t edge)
{
    rect(l,x+3,y+4,w,h,0x5E86A3);rect(l,x,y,w,h,edge);
    rect(l,x+3,y+3,w-6,h-6,fill);rect(l,x+4,y+4,w-8,3,0xFFF2B3);
    for(int j=0;j<2;j++)for(int i=0;i<2;i++)rect(l,x+8+i*(w-18),y+8+j*(h-18),2,2,edge);
}
static void cloud(lv_layer_t *l,int x,int y,int w,int h,uint32_t c)
{
    rect(l,x,y+h*2/3,w,h/3,c);rect(l,x+w/8,y+h/3,w*3/4,h/3,c);
    rect(l,x+w/3,y,w*5/12,h/3,c);
}
static void line(lv_layer_t *l,int x,int y,int xx,int yy,uint32_t color)
{
    lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);d.p1.x=x;d.p1.y=y;d.p2.x=xx;d.p2.y=yy;
    d.color=lv_color_hex(color);d.width=1;lv_draw_line(l,&d);
}
static void polygon(lv_layer_t *l,const lv_point_t *p,int n,uint32_t c)
{
    for(int i=1;i<n-1;i++) {
        lv_draw_triangle_dsc_t d;lv_draw_triangle_dsc_init(&d);
        d.p[0]=(lv_point_precise_t){p[0].x,p[0].y};d.p[1]=(lv_point_precise_t){p[i].x,p[i].y};
        d.p[2]=(lv_point_precise_t){p[i+1].x,p[i+1].y};d.color=lv_color_hex(c);lv_draw_triangle(l,&d);
    }
}
static void framed(lv_layer_t *l,int x,int y,int w,int h,uint32_t base,uint32_t edge,int radius)
{
    if(eva()) {
        int c=LV_MIN(12,h/3);
        for(int j=0;j<h;j++) {int inset=LV_MAX(0,c-LV_MIN(j,h-1-j));rect(l,x+inset,y+j,w-2*inset,1,base);}
        lv_point_t p[]={{x+c,y},{x+w-c-1,y},{x+w-1,y+c},{x+w-1,y+h-c-1},
                       {x+w-c-1,y+h-1},{x+c,y+h-1},{x,y+h-c-1},{x,y+c}};
        for(int i=0;i<8;i++)line(l,p[i].x,p[i].y,p[(i+1)%8].x,p[(i+1)%8].y,edge);
        line(l,x+c,y,x+c+32,y,0xBDA0EF);
    } else {
        lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_color=lv_color_hex(base);d.bg_opa=255;
        d.radius=radius;d.border_width=1;d.border_color=lv_color_hex(edge);
        lv_area_t a={x,y,x+w-1,y+h-1};lv_draw_rect(l,&d,&a);
        a.x1+=4;a.x2-=4;a.y1+=4;a.y2-=4;d.bg_opa=0;d.border_color=lv_color_hex(0x446251);d.radius=LV_MAX(0,radius-3);lv_draw_rect(l,&d,&a);
    }
}
static void snow(lv_layer_t *l,int x,int y,int r)
{
    uint32_t c=0x4D7861;
    line(l,x-r,y,x+r,y,c);line(l,x-r/2,y-r,x+r/2,y+r,c);line(l,x+r/2,y-r,x-r/2,y+r,c);
    for(int i=-1;i<=1;i+=2){line(l,x+i*r*3/4,y,x+i*r,y-3,c);line(l,x+i*r*3/4,y,x+i*r,y+3,c);}
}
static void featured_sheet(lv_layer_t *l,int x,int y,int w,int h,int controls)
{
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_opa=255;
    lv_color_t cs[]={lv_color_hex(eva()?0x191426:0x14372D),lv_color_hex(eva()?0x101018:0x091F18)};
    lv_grad_init_stops(&d.bg_grad,cs,NULL,NULL,2);d.bg_grad.dir=LV_GRAD_DIR_VER;
    lv_area_t a={x,y,x+w-1,y+h-1};lv_draw_rect(l,&d,&a);
    if(eva()) {
        for(int i=16;i<w;i+=32)line(l,x+i,y+54,x+i,y+h,0x282036);
        for(int j=63;j<h;j+=32)line(l,x,y+j,x+w,y+j,0x282036);
        for(int i=0;i<6;i++) {line(l,x+29+i*12,y+70,x+34+i*12,y+76,0xB48251);line(l,x+29+i*12,y+h-16,x+34+i*12,y+h-10,0xB48251);}
    } else {
        static const int flakes[][3]={{24,15,7},{98,30,8},{22,71,12},{38,86,8},{94,68,9},{64,91,9},{89,77,12},{77,70,6}};
        for(unsigned i=0;i<sizeof(flakes)/sizeof(flakes[0]);i++)snow(l,x+w*flakes[i][0]/100,y+h*flakes[i][1]/100,flakes[i][2]);
        for(int i=0;i<9;i++){int sx=x+28+(i*341)%(w-55),sy=y+174+(i*113)%(h-190);line(l,sx-3,sy,sx+3,sy,0xC8AC6C);line(l,sx,sy-3,sx,sy+3,0xC8AC6C);}
    }
    if(controls) {
        framed(l,x+24,y+70,w-48,h-112,eva()?0x191725:0x142F26,eva()?0x8B75A4:0x78947B,14);
        line(l,x+46,y+139,x+w-48,y+139,eva()?0x7F708F:0x6B8776);
    }
}
/* Coordinates are native LVGL polygons/rectangles, scaled into the reserved
 * object. The object never participates in hit testing or scroll extents. */
static void unit_poly(lv_layer_t *l,int x,int y,int w,const int pts[][2],int n,uint32_t color)
{
    lv_point_t p[12];for(int i=0;i<n;i++)p[i]=(lv_point_t){x+pts[i][0]*w/100,y+pts[i][1]*w/100};polygon(l,p,n,color);
}
#define UNIT(color,...) do {const int pts[][2]={__VA_ARGS__};unit_poly(l,x,y,w,pts,sizeof(pts)/sizeof(pts[0]),color);}while(0)
static void unit01(lv_layer_t *l,int x,int y,int w)
{
    UNIT(0x735096,{43,23},{53,0},{51,18},{65,20},{72,41},{63,66},{37,66},{28,41},{33,27});
    UNIT(0x251C33,{34,33},{46,25},{63,28},{68,41},{60,60},{43,65},{32,46});
    UNIT(0x9164BB,{35,35},{45,29},{50,33},{58,29},{66,34},{61,47},{51,56},{40,47});
    UNIT(0xC4F45C,{36,36},{48,41},{44,46},{38,43});
    UNIT(0xC4F45C,{51,41},{65,36},{62,44},{54,47});
    UNIT(0x30233F,{46,46},{53,45},{58,53},{52,61},{44,55});
    UNIT(0x77519C,{47,49},{52,48},{55,53},{51,58},{46,54});
    UNIT(0x594376,{19,28},{23,28},{29,48},{37,54},{39,69},{9,69},{5,59},{15,45});
    UNIT(0x594376,{79,28},{82,28},{87,47},{94,58},{90,69},{63,69},{66,53},{74,47});
    UNIT(0xA579CA,{19,48},{27,54},{30,67},{12,67},{10,58});
    UNIT(0xA579CA,{78,48},{86,54},{89,58},{85,67},{68,67},{72,54});
    UNIT(0x292035,{36,56},{44,63},{55,63},{64,56},{61,70},{38,70});
    UNIT(0xC4F45C,{39,61},{47,65},{57,62},{55,69},{41,69});
    UNIT(0xFFA45C,{15,54},{22,54},{23,57},{14,57});
    UNIT(0xFFA45C,{14,59},{24,59},{25,62},{14,62});
    UNIT(0xFFA45C,{78,54},{86,54},{86,57},{77,57});
    UNIT(0xFFA45C,{76,59},{86,59},{85,62},{75,62});
}
#undef UNIT
static void santa(lv_layer_t *l,int x,int y,int s)
{
    static const char *rows[]={
        "......RRR.......","....RRRRRR......","...RRRRRRRR.....","..WWWWWWWWWW....",
        "..WSSBSSBSWW....","..WSSSSSSSWW....","...WWWWWWWW.....","...WWWWWWW......",
        "..RRWWWWWRR.....",".RRRRWWWRRRR....",".WRRRRWRRRRW....","..RRRRWRRRR.B...",
        "..BBBBYBBBB.BB..","...RRRRRRR.BBB..","...RRR.RRR..B...","...RRR.RRR......",
        "..BBBB.BBBB....."};
    for(int j=0;j<17;j++)for(int i=0;i<16;i++) {
        char c=rows[j][i];uint32_t color=c=='R'?0xC64851:c=='W'?0xFFF3D2:c=='S'?0xF6B38C:c=='B'?0x58362E:0xF1C778;
        if(c!='.')rect(l,x+i*s,y+j*s,s,s,color);
    }
}
static void gift(lv_layer_t *l,int x,int y,int s)
{
    rect(l,x,y+2*s,8*s,7*s,0xA94859);rect(l,x+3*s,y,s,9*s,0xF1C778);
    rect(l,x+s,y,6*s,s,0xF1C778);rect(l,x+2*s,y+s,4*s,s,0xF1C778);
}
static void reindeer(lv_layer_t *l,int x,int y,int s)
{
    rect(l,x+2*s,y+8*s,12*s,4*s,0xAA7950);rect(l,x+10*s,y+4*s,5*s,7*s,0xAA7950);
    rect(l,x+11*s,y+5*s,s,s,0xF6CDA0);rect(l,x+14*s,y+5*s,s,s,0xC64851);
    rect(l,x+2*s,y+12*s,s,2*s,0x583F2C);rect(l,x+4*s,y+12*s,s,2*s,0xAA7950);
    rect(l,x+10*s,y+12*s,s,2*s,0x583F2C);rect(l,x+12*s,y+12*s,s,2*s,0xAA7950);
    rect(l,x+s,y+9*s,s,s,0xAA7950);
    for(int i=0;i<2;i++){int xx=x+(11+i*2)*s;rect(l,xx,y,s,4*s,0x583F2C);rect(l,xx-s,y+s,s,s,0x583F2C);}
}
static void art_draw(lv_event_t *e)
{
    lv_obj_t *o=lv_event_get_target(e);lv_area_t a;lv_obj_get_coords(o,&a);lv_layer_t *l=lv_event_get_layer(e);
    int small=(int)(intptr_t)lv_event_get_user_data(e),x=a.x1,y=a.y1,w=lv_area_get_width(&a);
    if(eva()) {
        if(!small){lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_color=lv_color_hex(0x282035);d.bg_opa=255;d.radius=LV_RADIUS_CIRCLE;d.border_width=1;d.border_color=lv_color_hex(0x735096);lv_area_t base={x,y+130,x+w-1,y+158};lv_draw_rect(l,&d,&base);}
        unit01(l,x+(small?0:24),y,small?w:w-48);
    } else {
        if(small){santa(l,x,y,4);gift(l,x+76,y+36,4);}
        else {reindeer(l,x+9,y+27,7);santa(l,x+126,y,7);gift(l,x+248,y+77,6);line(l,x,y+125,x+w,y+125,0x46785B);}
    }
}
lv_obj_t *ui_shade_skin_art(lv_obj_t *sheet,int controls)
{
    if(!ui_shade_skin_featured())return NULL;
    lv_obj_update_layout(sheet);
    int w=lv_obj_get_width(sheet),h=lv_obj_get_height(sheet),landscape=w>h;
    lv_obj_t *o=lv_obj_create(sheet);lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(o,LV_OBJ_FLAG_IGNORE_LAYOUT);
    if(controls){lv_obj_set_size(o,eva()?104:112,74);lv_obj_set_pos(o,landscape?580:w-162,landscape?h-133:628);}
    else {lv_obj_set_size(o,eva()?252:316,eva()?160:126);lv_obj_set_pos(o,w-(eva()?348:371),h-(eva()?194:169));}
    lv_obj_add_event_cb(o,art_draw,LV_EVENT_DRAW_MAIN,(void *)(intptr_t)controls);lv_obj_update_layout(o);return o;
}
static void sheet_draw(lv_event_t *e)
{
    if(!ui_shade_skin_active())return;
    lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
    lv_layer_t *l=lv_event_get_layer(e);int x=a.x1,y=a.y1,w=lv_area_get_width(&a),h=lv_area_get_height(&a);
    int mc=minecraft(),controls=(int)(intptr_t)lv_event_get_user_data(e);
    if(ui_shade_skin_featured()){featured_sheet(l,x,y,w,h,controls);return;}
    lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.bg_opa=255;
    lv_color_t colors[]={lv_color_hex(mc?0x72B6DF:0x69B2F3),lv_color_hex(mc?0xB7DAD8:0xC4E6FA)};
    lv_grad_init_stops(&d.bg_grad,colors,NULL,NULL,2);d.bg_grad.dir=LV_GRAD_DIR_VER;
    lv_draw_rect(l,&d,&a);
    cloud(l,x+w/5+10,y+89,110,34,mc?0xC6E7EC:0xE3F4FF);
    cloud(l,x+w*(mc?55:70)/100,y+(mc?h*69/100:h*5/8),110,34,mc?0xC6E7EC:0xE3F4FF);
    cloud(l,x+w*(mc?83:87)/100,y+(mc?h*64/100:h*2/3),110,34,mc?0xC6E7EC:0xE3F4FF);
    if(mc) {
        int start=w>900?366:0;
        for(int i=start;i<w;i+=18) {
            int n=(i-start)/18;int hill=h-100-(int)(44*lv_trigo_sin(n*12+90)/32767);
            int hill2=h-52-(int)(22*lv_trigo_sin(n*12+120)/32767);
            rect(l,x+i,y+hill,18,h-hill, n%4?0x89B58E:0x94BC97);
            rect(l,x+i,y+hill2,18,h-hill2,n%3?0x6F986D:0x789F76);
        }
        rect(l,x,y+h-28,w,10,0x5F903D);rect(l,x,y+h-18,w,18,0x795333);
        static const uint32_t dirt[]={0x976A40,0x654831,0x88603D,0xAD7D47};
        for(int j=h-28;j<h;j+=5)for(int i=0;i<w;i+=8) {
            unsigned n=(unsigned)(i/8*17+j*31);
            rect(l,x+i,y+j,8,5,j<h-18?(n%3?0x739E43:0x8EB953):dirt[n%4]);
        }
    } else {
        for(int j=0;j<94;j++)rect(l,x+LV_MAX(0,56-j),y+h-121+j,112+j-LV_MAX(0,56-j),1,0x7EBCC6);
        for(int j=0;j<90;j++)rect(l,x+w-276-j*102/89,y+h-117+j,68+2*j*102/89,1,0x84BEC5);
        for(int i=0;i<2;i++) {
            int px=x+(i?w-114:278);rect(l,px+5,y+h-80,56,54,0x1C8545);
            rect(l,px+12,y+h-76,11,50,0x70C85B);
            rect(l,px,y+h-89,66,15,0x296F39);rect(l,px+3,y+h-86,60,9,0x59B85F);
        }
        rect(l,x,y+h-27,w,7,0xF5C26D);rect(l,x,y+h-20,w,20,0xB26843);
        for(int j=0;j<2;j++) {
            rect(l,x,y+h-20+j*10,w,1,0x71442E);
            for(int i=j*20;i<w;i+=40)rect(l,x+i,y+h-20+j*10,1,10,0x71442E);
        }
    }
    if(controls) {
        int py=mc?68:71,ph=h-py-(mc?32:40);
        if(mc) {
            bevel(l,x+22,y+py,w-44,ph,0x343E34,0x222D25,0x85937F,0x222D25,7);
            rect(l,x+37,y+py+15,w-74,ph-30,0x323C32);
            grain(l,x+40,y+py+16,w-80,ph-34,12,0x364035,0x303A30);
            rect(l,x+38,y+146,w-76,2,0x7F8E72);
        } else {
            brick(l,x+23,y+py,w-48,ph,0xE8F5FF,0x426A91);
            rect(l,x+45,y+136,w-94,2,0xA0C6E5);
        }
    }
}
void ui_shade_skin_sheet(lv_obj_t *sheet,int controls)
{
    lv_obj_set_style_radius(sheet,0,0);
    lv_obj_add_event_cb(sheet,sheet_draw,LV_EVENT_DRAW_MAIN,(void *)(intptr_t)controls);
}
static void surface_draw(lv_event_t *e)
{
    if(!ui_shade_skin_active())return;
    lv_obj_t *o=lv_event_get_target(e);lv_area_t a;lv_obj_get_coords(o,&a);
    int x=a.x1,y=a.y1,w=lv_area_get_width(&a),h=lv_area_get_height(&a);
    int role=(int)(intptr_t)lv_event_get_user_data(e),mc=minecraft();lv_layer_t *l=lv_event_get_layer(e);
    int active=lv_obj_has_state(o,LV_STATE_USER_1);
    if(ui_shade_skin_featured()) {
        uint32_t base=eva()?(role==UI_SHADE_CARD?0x191725:role==UI_SHADE_TOGGLE?(active?0x38274F:0x272236):role==UI_SHADE_BUTTON?0x42334F:0x272236):
            (role==UI_SHADE_CARD?0x1D392F:role==UI_SHADE_TOGGLE?(active?0x244D3A:0x332C2E):role==UI_SHADE_BUTTON?0x4B2832:0x332C2E);
        framed(l,x,y,w,h,base,eva()?0x927BAA:0x76947B,14);
        if(eva() && active){line(l,x+13,y,x+46,y,0xC4F45C);line(l,x+w-13,y+h-1,x+w-1,y+h-13,0xC4F45C);}
        if(eva() && role==UI_SHADE_CARD){line(l,x+13,y,x+46,y,0xC4F45C);line(l,x+w-13,y+h-1,x+w-1,y+h-13,0xC4F45C);}
        return;
    }
    if(mc) {
        uint32_t base=role==UI_SHADE_CARD?0xE5DCC0:role==UI_SHADE_TOGGLE?(active?0x4F6342:0x535B50):role==UI_SHADE_BUTTON?0x6C7956:0x303A30;
        bevel(l,x,y,w,h,base,role==UI_SHADE_CARD?0x7D896D:0x222D25,
              role==UI_SHADE_CARD?0xF5ECD0:0x89977E,role==UI_SHADE_CARD?0xB4A989:0x3E493A,5);
        grain(l,x+10,y+12,w-20,h-24,12,role==UI_SHADE_CARD?0xE9E0C5:base+0x040404,
              role==UI_SHADE_CARD?0xDED4B7:base-0x030303);
    } else {
        uint32_t base=role==UI_SHADE_CARD?0xFFF1C5:role==UI_SHADE_TOGGLE?(active?0xCCE6B5:0xFFE7A8):role==UI_SHADE_BUTTON?0xFFD363:0xD6E9F9;
        brick(l,x,y,w,h,base,role==UI_SHADE_TOGGLE&&active?0x547F47:role==UI_SHADE_SLIDER_PANEL?0x6E8FAF:0xAA723D);
    }
}
static void surface_ext_draw(lv_event_t *e)
{
    if(ui_theme_current()==UI_THEME_MARIO)lv_event_set_ext_draw_size(e,4);
}
void ui_shade_skin_surface(lv_obj_t *o,int role)
{
    lv_obj_set_style_bg_opa(o,0,0);lv_obj_set_style_radius(o,0,0);lv_obj_set_style_border_width(o,0,0);
    lv_obj_set_style_shadow_width(o,0,0);lv_obj_set_style_opa(o,255,LV_STATE_DISABLED);
    lv_obj_add_event_cb(o,surface_draw,LV_EVENT_DRAW_MAIN,(void *)(intptr_t)role);
    lv_obj_add_event_cb(o,surface_ext_draw,LV_EVENT_REFR_EXT_DRAW_SIZE,NULL);
    lv_obj_refresh_ext_draw_size(o);
}
void ui_shade_skin_text(lv_obj_t *o,uint32_t c) { lv_obj_set_style_text_color(o,lv_color_hex(c),0); }
/* A stepped capsule is drawn as horizontal scanlines, including its outline.
 * Only the scanline width changes near either end; fill clips to the real
 * percentage in screen space and to LVGL's inherited parent clip. */
static int inset_for(int y,int h,int w)
{
    int edge=LV_MIN(y,h-1-y),step=LV_MAX(4,w/12);
    if(edge<step)return step*3;
    if(edge<step*2)return step*2;
    if(edge<step*3)return step;
    if(edge<step*4)return step/2;
    return 0;
}
static void capsule_shape(lv_layer_t *l,const lv_area_t *a,uint32_t c,int inner)
{
    int w=lv_area_get_width(a),h=lv_area_get_height(a);
    for(int j=inner;j<h-inner;) {
        int inset=inset_for(j-inner,h-2*inner,w)+inner,end=j+1;
        while(end<h-inner && inset_for(end-inner,h-2*inner,w)+inner==inset)end++;
        rect(l,a->x1+inset,a->y1+j,w-2*inset,end-j,c);j=end;
    }
}
void ui_shade_skin_capsule(lv_event_t *e,int brightness,int percent)
{
    lv_layer_t *l=lv_event_get_layer(e);lv_area_t a,clip=l->_clip_area;
    lv_obj_get_coords(lv_event_get_target(e),&a);int mc=minecraft();
    if(ui_shade_skin_featured()) {
        uint32_t track=eva()?0x342840:0x163A2D,edge=eva()?0x927BAA:0x78947B;
        uint32_t fill=eva()?(brightness?0xCDF86C:0xBDA0EF):(brightness?0xF1CD86:0xA4DEB9);
        lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
        d.bg_color=lv_color_hex(track);d.bg_opa=255;d.border_color=lv_color_hex(edge);d.border_width=2;lv_draw_rect(l,&d,&a);
        lv_area_t part=clip;part.y1=LV_MAX(part.y1,a.y2+1-lv_area_get_height(&a)*percent/100);
        if(percent>0 && part.y1<=part.y2){l->_clip_area=part;d.bg_color=lv_color_hex(fill);lv_draw_rect(l,&d,&a);
            part.y2=LV_MIN(part.y1+3,part.y2);l->_clip_area=part;d.bg_color=lv_color_hex(0xFFF4D7);lv_draw_rect(l,&d,&a);}
        l->_clip_area=clip;
        uint32_t ink=percent>=24?0x23352B:ui_shade_skin_ink(0);int cx=(a.x1+a.x2)/2,cy=a.y2-47;
        if(brightness){lv_area_t sun={cx-7,cy-7,cx+7,cy+7};d.radius=LV_RADIUS_CIRCLE;d.border_width=0;d.bg_color=lv_color_hex(ink);lv_draw_rect(l,&d,&sun);
            for(int i=0;i<8;i++){int xx=lv_trigo_cos(i*45),yy=lv_trigo_sin(i*45);line(l,cx+xx*12/32767,cy+yy*12/32767,cx+xx*16/32767,cy+yy*16/32767,ink);}}
        else {rect(l,cx-13,cy-5,7,10,ink);lv_point_t p[]={{cx-6,cy-5},{cx+3,cy-11},{cx+3,cy+11},{cx-6,cy+5}};polygon(l,p,4,ink);
            if(percent){line(l,cx+10,cy-8,cx+14,cy-4,ink);line(l,cx+14,cy-4,cx+14,cy+4,ink);line(l,cx+14,cy+4,cx+10,cy+8,ink);}
            else{line(l,cx+9,cy-6,cx+19,cy+6,ink);line(l,cx+19,cy-6,cx+9,cy+6,ink);}}
        return;
    }
    uint32_t track=mc?0x222B25:0x5B88A8,accent=mc?(brightness?0x92B64F:0x69A6AE):(brightness?0xF6B536:0x60B366);
    if(mc) {capsule_shape(l,&a,0x93A28A,0);capsule_shape(l,&a,track,2);}
    else {
        lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
        d.bg_color=lv_color_hex(track);d.bg_opa=255;d.border_width=3;d.border_color=lv_color_hex(0x355E79);
        lv_draw_rect(l,&d,&a);
    }
    lv_area_t fill=a;fill.y1=a.y2+1-lv_area_get_height(&a)*percent/100;
    fill.x1=LV_MAX(fill.x1,clip.x1);fill.x2=LV_MIN(fill.x2,clip.x2);
    fill.y1=LV_MAX(fill.y1,clip.y1);fill.y2=LV_MIN(fill.y2,clip.y2);
    if(percent>0&&fill.x1<=fill.x2&&fill.y1<=fill.y2) {
        l->_clip_area=fill;
        if(mc)capsule_shape(l,&a,accent,2);
        else {
            lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
            d.bg_color=lv_color_hex(accent);d.bg_opa=255;d.border_width=3;d.border_color=lv_color_hex(0x355E79);
            lv_draw_rect(l,&d,&a);
        }
        /* Use the identical silhouette for highlights, including at 100%. */
        lv_area_t band=fill;band.y2=LV_MIN(fill.y1+4,fill.y2);l->_clip_area=band;
        if(mc)capsule_shape(l,&a,brightness?0xB8D779:0xA7CFCC,2);
        else {
            lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
            d.bg_color=lv_color_hex(brightness?0xFFE17B:0xA4E28E);d.bg_opa=255;
            d.border_width=3;d.border_color=lv_color_hex(0x355E79);lv_draw_rect(l,&d,&a);
        }
        band=fill;band.x1=LV_MAX(fill.x1,a.x1+8);band.x2=LV_MIN(fill.x2,a.x1+12);
        band.y1=LV_MAX(fill.y1+7,a.y1+4);band.y2=LV_MIN(fill.y2,a.y2-22);
        if(band.x1<=band.x2&&band.y1<=band.y2) {
            l->_clip_area=band;
            if(mc)capsule_shape(l,&a,brightness?0xB1CC6A:0x89BEC2,2);
            else {
                lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
                d.bg_color=lv_color_hex(brightness?0xFFE49C:0xA4E28E);d.bg_opa=255;lv_draw_rect(l,&d,&a);
            }
        }
    }
    l->_clip_area=clip;
    uint32_t ink=percent>=24?(mc?0x213D2D:brightness?0x794504:0x1F6136):(mc?0xD3E1C6:0xE9F5FF);
    int cx=(a.x1+a.x2)/2,cy=a.y2-34;
    if(brightness) {
        rect(l,cx-7,cy-7,14,14,ink);
        static const int8_t rays[8][2]={{0,-15},{11,-11},{15,0},{11,11},{0,15},{-11,11},{-15,0},{-11,-11}};
        for(int i=0;i<8;i++)rect(l,cx+rays[i][0]-2,cy+rays[i][1]-2,4,4,ink);
    } else {
        rect(l,cx-14,cy-6,8,12,ink);rect(l,cx-7,cy-11,5,22,ink);rect(l,cx-3,cy-15,6,30,ink);
        if(percent)rect(l,cx+9,cy-8,4,16,ink);
        else {rect(l,cx+8,cy-7,4,4,ink);rect(l,cx+12,cy-3,4,4,ink);rect(l,cx+8,cy+1,4,4,ink);rect(l,cx+16,cy-7,4,4,ink);rect(l,cx+16,cy+1,4,4,ink);}
    }
}
