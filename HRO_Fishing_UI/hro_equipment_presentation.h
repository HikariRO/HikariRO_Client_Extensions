#ifndef HRO_EQUIPMENT_PRESENTATION_H
#define HRO_EQUIPMENT_PRESENTATION_H
#include "hro_equipment_protocol.h"

/* A view-only projection: the server's one-based ordinals never change.
 * Hide only literal, iconless Cancel commands. Do not hide equipment,
 * Back, page navigation, or arbitrary similarly named actions. */
typedef struct HroEqPresentation {
	uint32_t count,confirm;
	int direct;
	uint32_t ordinal[HRO_EQ_MAX_ROWS];
} HroEqPresentation;
static int hro_eq_cancel_row(const HroEqRow* row) {
	return !row->item&&!strcmp(row->text,"Cancel");
}
#define HRO_EQ_DIRECT_PREFIX "Apply to "
static int hro_eq_direct_label(const HroEqRow* row) {
	return !strncmp(row->text,HRO_EQ_DIRECT_PREFIX,sizeof(HRO_EQ_DIRECT_PREFIX)-1)&&
		row->text[sizeof(HRO_EQ_DIRECT_PREFIX)-1];
}
static int hro_eq_direct_row(const HroEqRow* row) {
	return row->item&&hro_eq_direct_label(row);
}
static int hro_eq_page_row(const HroEqRow* row) {
	return !row->item&&(!strcmp(row->text,"Previous page")||!strcmp(row->text,"Next page"));
}
static void hro_eq_present(const HroEqView* view,HroEqPresentation* out) {
	memset(out,0,sizeof(*out));
	if(view->type!=HRO_EQ_MENU||view->count>HRO_EQ_MAX_ROWS) return;
	for(uint32_t i=0;i<view->count;++i) {
		if(!hro_eq_cancel_row(&view->rows[i])) out->ordinal[out->count++]=i+1;
		if(hro_eq_direct_label(&view->rows[i]))out->direct=1;
	}
	/* Only an unambiguous binary confirmation is promoted to the footer.
	 * A one-item selection still requires a deliberate selection. */
	if(!out->direct&&view->count==2&&out->count==1) {
		uint32_t ordinal=out->ordinal[0];
		const HroEqRow* row=&view->rows[ordinal-1];
		if(!row->item&&(!strcmp(row->text,"Confirm")||!strcmp(row->text,"Apply"))) {
			out->confirm=ordinal;out->count=0;
		}
	}
}
static uint32_t hro_eq_primary_choice(const HroEqView* view,const HroEqPresentation* layout,int selected) {
	if(view->type!=HRO_EQ_MENU) return 0;
	if(layout->confirm) return layout->confirm;
	if(selected<0||(uint32_t)selected>=layout->count)return 0;
	uint32_t choice=layout->ordinal[selected];
	if(layout->direct) {
		uint32_t n=0;
		if(!hro_eq_direct_row(&view->rows[choice-1])||!hro_eq_preview_lines(view,choice,&n)||!n)return 0;
	}
	return choice;
}
static uint32_t hro_eq_navigation_choice(const HroEqView* view,const HroEqPresentation* layout,int selected) {
	if(!layout->direct||selected<0||(uint32_t)selected>=layout->count)return 0;
	uint32_t choice=layout->ordinal[selected];
	return hro_eq_page_row(&view->rows[choice-1])?choice:0;
}
static const char* hro_eq_visible_label(const HroEqRow* row,const HroEqPresentation* layout) {
	return layout->direct&&hro_eq_direct_label(row)?row->text+sizeof(HRO_EQ_DIRECT_PREFIX)-1:row->text;
}
#endif
