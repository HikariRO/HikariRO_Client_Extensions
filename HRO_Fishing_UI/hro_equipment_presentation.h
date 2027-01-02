#ifndef HRO_EQUIPMENT_PRESENTATION_H
#define HRO_EQUIPMENT_PRESENTATION_H
#include "hro_equipment_protocol.h"

/* A view-only projection: the server's one-based ordinals never change.
 * Hide only literal, iconless Cancel commands. Do not hide equipment,
 * Back, page navigation, or arbitrary similarly named actions. */
typedef struct HroEqPresentation {
	uint32_t count,confirm;
	int direct,grouped;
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
/* Grouped pages are a local projection of exact server ordinals. Invalid
 * metadata must never turn a target-only click into an Apply action. */
static void hro_eq_present_grouped(const HroEqView* view,HroEqPresentation* out) {
	out->grouped=1;out->direct=1;
	if(!view->rows_ready||view->kind!=1)return;
	uint32_t matched=0;
	for(uint32_t i=0;i<view->count;++i) {
		const HroEqRow* row=&view->rows[i];
		const HroEqRowPreview* preview=hro_eq_find_preview(view,i+1);
		if(hro_eq_cancel_row(row)||hro_eq_page_row(row)) {
			if(preview)goto invalid;
			if(hro_eq_page_row(row))out->ordinal[out->count++]=i+1;
			continue;
		}
		if(!hro_eq_direct_row(row)||!preview||!preview->gear||preview->count<2||
			!preview->lines[0].item||!preview->lines[0].text[0])goto invalid;
		++matched;
		int seen=0;
		for(uint32_t j=0;j<out->count;++j) {
			const HroEqRowPreview* prior=hro_eq_find_preview(view,out->ordinal[j]);
			if(prior&&prior->gear==preview->gear) {
				if(prior->lines[0].item!=preview->lines[0].item||
					strcmp(prior->lines[0].text,preview->lines[0].text))goto invalid;
				seen=1;break;
			}
		}
		if(!seen)out->ordinal[out->count++]=i+1;
	}
	if(matched&&matched==view->preview_count)return;
invalid:
	out->count=0;
}
static const HroEqLine* hro_eq_group_equipment(const HroEqView* view,const HroEqPresentation* layout,int selected) {
	if(!layout->grouped||selected<0||(uint32_t)selected>=layout->count)return NULL;
	const HroEqRowPreview* row=hro_eq_find_preview(view,layout->ordinal[selected]);
	return row?row->lines:NULL;
}
static uint32_t hro_eq_group_choices(const HroEqView* view,const HroEqPresentation* layout,int selected,uint32_t* choices) {
	if(!hro_eq_group_equipment(view,layout,selected))return 0;
	const HroEqRowPreview* group=hro_eq_find_preview(view,layout->ordinal[selected]);
	uint32_t n=0;
	for(uint32_t i=0;i<view->count;++i) {
		const HroEqRowPreview* row=hro_eq_find_preview(view,i+1);
		if(row&&row->gear==group->gear&&n<HRO_EQ_PREVIEW_ROWS)choices[n++]=i+1;
	}
	return n;
}
static uint32_t hro_eq_group_choice(const HroEqView* view,const HroEqPresentation* layout,int selected,int result) {
	uint32_t choices[HRO_EQ_PREVIEW_ROWS];
	uint32_t n=hro_eq_group_choices(view,layout,selected,choices);
	return result>=0&&(uint32_t)result<n?choices[result]:0;
}
static void hro_eq_present(const HroEqView* view,HroEqPresentation* out) {
	memset(out,0,sizeof(*out));
	if(view->type!=HRO_EQ_MENU||view->count>HRO_EQ_MAX_ROWS) return;
	if(view->grouped){hro_eq_present_grouped(view,out);return;}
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
	if(view->type!=HRO_EQ_MENU||layout->grouped) return 0;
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
/* Result/acknowledgement windows only show the catalogue when the server
 * explicitly published a no-eligible-equipment snapshot. */
static int hro_eq_catalog_available(const HroEqView* view) {
	return view->catalog_ready && view->catalog_count &&
		(view->type==HRO_EQ_MENU || (view->type==HRO_EQ_CLOSE && view->catalog_auto));
}
static int hro_eq_catalog_auto_open(const HroEqView* view) {
	return hro_eq_catalog_available(view)&&view->type==HRO_EQ_CLOSE&&view->catalog_auto;
}
#endif
