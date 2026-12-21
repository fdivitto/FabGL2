' LLM Chat
' A chat with a language model: Ollama on your network, or any server with
' the OpenAI API. Set the WiFi network in Tools, Options and the constants
' below, run the program, write and press ENTER.
' While the model answers, ESC stops it.

' the server: the address alone is enough for Ollama, otherwise
' something like "http://192.168.1.10:8080/v1" or "https://api.openai.com/v1"
const SERVER  = "192.168.1.10"
const MODEL   = ""                  ' "" = the first model of the server
const API_KEY = ""                  ' Ollama doesn't need it

const TEMPERATURE = 0.7             ' 0 = precise, 1 = creative
const REASONING   = ""              ' "none" = faster with the reasoning models
const SHOW_THINKING = false         ' true = show the reasoning (also /think)
const PERSONA = "You are a friendly assistant. Answer briefly, without Markdown, tables and emoji."

llmserver SERVER, MODEL, API_KEY
llmsystem PERSONA
llmset "temperature", TEMPERATURE
llmset "reasoning_effort", REASONING        ' "" = not sent

thinking = SHOW_THINKING
llmset "show_thinking", thinking

word = ""                           ' word being received (see Write)

cls
color brightcyan
print "LLM Chat - {SERVER}"
color gray
print "Commands: /new  /models  /model name  /think  /quit"
print
wifi

do
  color brightgreen
  input "> ", question
  question = trim(question)
  select case lcase(question)
    case ""
      ' nothing to ask
    case "/quit"
      exit do
    case "/new"
      llmclear
      Info "New conversation"
    case "/think"
      thinking = not thinking
      llmset "show_thinking", thinking
      if thinking then Info "The reasoning is shown" else Info "The reasoning is hidden"
    case "/models"
      foreach name in llmmodels
        Info name
      next
      ShowError
    case else
      if left(lcase(question), 7) = "/model " then
        llmset "model", trim(mid(question, 8))
        Info "Model changed"
      else
        Ask question
      end if
  end select
loop
cls


' sends a question and shows the answer while it arrives
sub Ask(text)
  local start = timer, waiting = true, reasoning = false, state
  llmsend text
  while llmbusy
    if llmreceive(100) then
      if waiting then ClearLine
      waiting = false
      if reasoning and not llmthinking then
        Write chr(10) & chr(10), cyan       ' end of the reasoning
      end if
      reasoning = llmthinking
      if reasoning then Write llmtext, cyan else Write llmtext, brightwhite
    elseif waiting then
      ' nothing yet: loading the model, reading the question, reasoning
      if llmthinking then state = "thinking" else state = "waiting"
      locate csrlin, 1
      color gray
      print "({state}... {int(timer - start)} s)";
    end if
    if inkey = "ESC" then llmstop
  wend
  if waiting then
    ClearLine
  else
    Write " ", brightwhite          ' shows the last word
    print
  end if
  ShowError
  print
end sub

' prints text without breaking the words at the end of the rows
sub Write(text, ink)
  local i, c
  color ink
  for i = 1 to len(text)
    c = mid(text, i, 1)
    if c = " " or c = chr(10) then
      if pos + len(word) > columns then print
      print word;
      word = ""
      if c = " " then
        if pos < columns then print " ";
      else
        print
      end if
    else
      word = word & c
    end if
  next
end sub

sub ClearLine
  locate csrlin, 1
  print space(30);
  locate csrlin, 1
end sub

sub Info(text)
  color brightyellow
  print text
end sub

sub ShowError
  if llmerror <> "" then
    color brightred
    print "Error: "; llmerror
  end if
end sub
