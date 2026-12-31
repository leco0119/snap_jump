// SPDX-License-Identifier: Apache-2.0
#include "../../app_game/include/freight.h"
/* A common scale on both axes keeps the small team map and viewport
 * proportional, even in the tall shaft. Route points are in world pixels. */
static inline void fg_locator(canvas_t c,const sj_game_t *g,int height,
                              const int (*route)[2],int n)
{
    int scale=(g->width+78)/79;
    if ((height+61)/62>scale) scale=(height+61)/62;
    /* The high receiving platform occupies the top right for both
     * journeys. Keep the map on a stable side throughout the transfer. */
    int edge=g->level==SJ_FREIGHT && g->works.stage>=FR_SORT ? 11 : 374;
    int x=edge+47-g->width/(2*scale), y=50-height/(2*scale);
    mail_panel(c,edge,10,95,80,FG_DEEP);
    for (int i=1;i<n;++i)
        mail_line(c,x+route[i-1][0]/scale,y+route[i-1][1]/scale,
                  x+route[i][0]/scale,y+route[i][1]/scale,1,FG_STEEL_LIT);
    if (n) {
        int tx=x+route[n-1][0]/scale, ty=y+route[n-1][1]/scale;
        mail_rect(c,tx,ty-8,2,9,FG_WHITE);
        mail_rect(c,tx+2,ty-8,6,4,FG_YELLOW);
    }
    int u=x+g->camera/scale,v=y+g->factory.camera_y/scale, span=SJ_SIZE/scale;
    mail_rect(c,u,v,span,2,FG_WHITE);
    mail_rect(c,u,v+span-2,span,2,FG_WHITE);
    mail_rect(c,u,v,2,span,FG_WHITE);
    mail_rect(c,u+span-2,v,2,span,FG_WHITE);
    for (unsigned i=g->count;i-- > 0;) {
        int px=x+g->players[i].x/SJ_SUB/scale;
        int py=y+(g->players[i].y/SJ_SUB-SJ_HAT/2)/scale;
        mail_dot(c,px,py,3,FG_INK);
        mail_dot(c,px,py,2,mail_coats[i]);
    }
}
