declare i32 @minic_read()
declare void @minic_write(i32)

define i32 @main() {
entry:
  %n = call i32 @minic_read()
  %factor = mul i32 3, 4
  %offset = add i32 %factor, 2
  %result = add i32 %n, %offset
  call void @minic_write(i32 %result)
  ret i32 0
}
