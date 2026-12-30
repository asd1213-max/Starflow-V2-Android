# 成品默认不开启混淆；如开启请保留 kotlinx.serialization / Retrofit 模型
-keepattributes *Annotation*,Signature,InnerClasses,EnclosingMethod
-keep class com.example.quotafloat.data.provider.**$* { *; }
-keep class com.example.quotafloat.bridge.** { *; }
