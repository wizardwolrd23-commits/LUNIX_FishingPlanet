#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include "lunyx_reflect.h"

/* Teste no computador da leitura profunda: Dictionary falso com entrada livre. */

typedef struct C C; typedef struct { int kind; int byref; C *klass; } T;
typedef struct { const char *name; T *type; size_t off; int flags; } Fd;
struct C { const char *name; C *parent; Fd f[6]; int nf; int valuetype; C *elem; int stride; };
static T tI4={8}, tU8={5}, tOBJ={0x1c}, tSZ={0x1d}, tSTR={0x0e}, tVT={0x11}, tI32v={8};

#define HDR 16   /* variante: offsets de struct incluem o cabecalho */
static C Entry = {"Entry",0,{{"hashCode",&tI4,HDR+0},{"next",&tI4,HDR+4},{"key",&tU8,HDR+8},{"value",&tOBJ,HDR+16}},4,1};
static C EntryArr = {"Entry[]",0,{{0}},0,0,&Entry,24};
static C Dict = {"Dictionary`2",0,{{"_entries",&tSZ,0x10},{"_count",&tI4,0x18}},2};
static C ParamDict = {"ParameterDictionary",&Dict,{{0}},0};
static C Int32 = {"Int32"}; static C Str = {"String"};

typedef struct { C *k; void *mon; } Obj;
static void *mkbox_int(int v){ struct {C*k;void*m;int v;} *o=calloc(1,24); o->k=&Int32; o->v=v; return o; }
static void *mkstr(const char*s){ struct {C*k;void*m;int32_t len;uint16_t ch[16];} *o=calloc(1,64); o->k=&Str; o->len=strlen(s); for(int i=0;s[i];i++)o->ch[i]=s[i]; return o; }

static const void *c_fields(const void *c, void **it){ C*k=(C*)c; size_t i=(size_t)*it; if(i>=k->nf) return 0; *it=(void*)(i+1); return &k->f[i]; }
static const char *c_name(const void*c){return ((C*)c)->name;}
static const void *c_parent(const void*c){return ((C*)c)->parent;}
static void *o_class(void*o){return ((Obj*)o)->k;}
static const char *f_name(const void*f){return ((Fd*)f)->name;}
static const void *f_type(const void*f){return ((Fd*)f)->type;}
static size_t f_off(const void*f){return ((Fd*)f)->off;}
static int f_flags(const void*f){return ((Fd*)f)->flags;}
static void f_get(void*o,const void*f,void*out){ Fd*fd=(Fd*)f; size_t sz=(fd->type->kind==0x1d||fd->type->kind==0x1c||fd->type->kind==0x0e)?8:4; memcpy(out,(char*)o+fd->off,sz);}
static int t_type(const void*t){return ((T*)t)->kind;}
static uint8_t byref(const void*t){return 0;}
static int32_t s_len(void*s){return ((int32_t*)s)[4];}
static const uint16_t *s_chars(void*s){return (uint16_t*)((char*)s+20);}
static void *unbox(void*o){return (char*)o+16;}
static uint32_t a_len(void*a){return ((uint32_t*)a)[3];}
static uint32_t a_hdr(void){return 32;}
static const void *elem(const void*c){return ((C*)c)->elem;}
static int stride(const void*c){return ((C*)c)->stride;}
static uint8_t vt(const void*c){return ((C*)c)->valuetype;}

void *lunyx_il2cpp_symbol(const char *n){
#define S(x,f) if(!strcmp(n,x)) return (void*)f;
 S("il2cpp_class_get_fields",c_fields) S("il2cpp_class_get_name",c_name) S("il2cpp_class_get_parent",c_parent)
 S("il2cpp_object_get_class",o_class) S("il2cpp_field_get_name",f_name) S("il2cpp_field_get_type",f_type)
 S("il2cpp_field_get_offset",f_off) S("il2cpp_field_get_flags",f_flags) S("il2cpp_field_get_value",f_get)
 S("il2cpp_type_get_type",t_type) S("il2cpp_type_is_byref",byref) S("il2cpp_string_length",s_len) S("il2cpp_string_chars",s_chars)
 S("il2cpp_object_unbox",unbox) S("il2cpp_array_length",a_len) S("il2cpp_array_object_header_size",a_hdr)
 S("il2cpp_class_get_element_class",elem) S("il2cpp_class_array_element_size",stride) S("il2cpp_class_is_valuetype",vt)
 return 0; }

int main(void){
  LunyxReflect r; const char *missing=0;
  lunyx_reflect_load(&r, 0, &missing);
  /* Entry[] com 3 entradas: 2 vivas, 1 livre */
  char *arr = calloc(1, 32 + 3*24);
  *(C**)arr = &EntryArr; *(uint32_t*)(arr+12) = 3;
  for (int i=0;i<3;i++){ char *e=arr+32+i*24; /* struct sem cabecalho: offsets-HDR */
     *(int32_t*)(e+0)=100+i; *(int32_t*)(e+4)= (i==1)? -5 : -1; *(uint8_t*)(e+8)= (uint8_t)(i+1); }
  *(void**)(arr+32+0*24+16)=mkbox_int(1779);
  *(void**)(arr+32+1*24+16)=mkbox_int(999);      /* livre: nao aparece */
  *(void**)(arr+32+2*24+16)=mkstr("Silver");
  char *dict = calloc(1,64); *(C**)dict=&ParamDict; *(void**)(dict+0x10)=arr; *(int32_t*)(dict+0x18)=3;
  char out[600];
  lunyx_reflect_format_deep(&r,(uint64_t)(uintptr_t)dict,3,out,sizeof out);
  puts(out);
  assert(strstr(out,"count=3 [1=Int32(1779), 3=\"Silver\"]"));
  assert(!strstr(out,"999"));
  puts("deep reflect ok");
}
